// C++ port of org.apache.lucene.codecs.lucene90.compressing.FieldsIndexWriter
// (Lucene 9.7.0).
// Phase 4 Task 10.

#include "FieldsIndexWriter.hpp"

#include <stdexcept>
#include <exception>

#include "../../../index/IndexFileNames.hpp"
#include "../../../store/ChecksumIndexInput.hpp"
#include "../../../store/Directory.hpp"
#include "../../../store/IOContext.hpp"
#include "../../../store/IndexInput.hpp"
#include "../../../store/IndexOutput.hpp"
#include "../../CodecUtil.hpp"
#include "../../../util/packed/DirectMonotonicWriter.hpp"
#include "../../../IOException.hpp"

namespace lucene::codecs::lucene90::compressing {

FieldsIndexWriter::FieldsIndexWriter(lucene::store::Directory& dir,
                                     const std::string& name,
                                     const std::string& suffix,
                                     const std::string& extension,
                                     const std::string& codecName,
                                     const uint8_t* id16,
                                     int blockShift,
                                     const lucene::store::IOContext& ioContext)
    : dir_(dir),
      name_(name),
      suffix_(suffix),
      extension_(extension),
      codecName_(codecName),
      id16_(id16),
      blockShift_(blockShift),
      ioContext_(ioContext) {
  // Create temp output for doc IDs
  docsOut_ = dir_.createTempOutput(name, codecName + "-doc_ids", ioContext);
  try {
    CodecUtil::writeHeader(*docsOut_, codecName + "Docs", VERSION_CURRENT);
    // Create temp output for file pointers
    filePointersOut_ = dir_.createTempOutput(name, codecName + "file_pointers", ioContext);
    CodecUtil::writeHeader(*filePointersOut_, codecName + "FilePointers", VERSION_CURRENT);
  } catch (...) {
    close();
    throw;
  }
}

FieldsIndexWriter::~FieldsIndexWriter() {
  try {
    close();
  } catch (...) {
    // Suppress exceptions in destructor
  }
}

void FieldsIndexWriter::writeIndex(int numDocs, int64_t startPointer) {
  if (startPointer < previousFP_) {
    throw std::runtime_error("startPointer must be >= previousFP");
  }
  docsOut_->writeVInt(numDocs);
  filePointersOut_->writeVLong(startPointer - previousFP_);
  previousFP_ = startPointer;
  totalDocs_ += numDocs;
  totalChunks_++;
}

void FieldsIndexWriter::finish(int numDocs, int64_t maxPointer,
                               lucene::store::IndexOutput& metaOut) {
  if (numDocs != totalDocs_) {
    throw std::runtime_error(
        "Expected " + std::to_string(numDocs) + " docs, but got " +
        std::to_string(totalDocs_));
  }

  // Close temp files and write footers
  CodecUtil::writeFooter(*docsOut_);
  CodecUtil::writeFooter(*filePointersOut_);
  docsOut_->close();
  filePointersOut_->close();

  // Create the final .fdx file
  std::string fname = lucene::index::IndexFileNames::segmentFileName(name_, suffix_, extension_);
  auto dataOut = dir_.createOutput(fname, ioContext_);

  try {
    // Write .fdx header
    CodecUtil::writeIndexHeader(*dataOut, codecName_ + "Idx", VERSION_CURRENT, id16_, suffix_);

    // Write metadata to metaOut (same order as FieldsIndexReader reads)
    metaOut.writeInt(numDocs);
    metaOut.writeInt(blockShift_);
    metaOut.writeInt(totalChunks_ + 1);
    metaOut.writeLong(dataOut->getFilePointer());

    // =========================================================================
    // Write docs array via DirectMonotonicWriter
    // =========================================================================
    {
      auto docsIn = dir_.openChecksumInput(docsOut_->getName(), lucene::store::IOContext{});
      CodecUtil::checkHeader(*docsIn, codecName_ + "Docs", VERSION_CURRENT,
                             VERSION_CURRENT);
      std::exception_ptr priorE = nullptr;
      try {
        auto docs = lucene::util::packed::DirectMonotonicWriter::getInstance(
            metaOut, *dataOut, totalChunks_ + 1, blockShift_);
        int64_t doc = 0;
        docs.add(doc);
        for (int i = 0; i < totalChunks_; ++i) {
          doc += docsIn->readVInt();
          docs.add(doc);
        }
        docs.finish();
        if (doc != totalDocs_) {
          throw lucene::IOException("Docs don't add up");
        }
      } catch (...) {
        priorE = std::current_exception();
      }
      try {
        CodecUtil::checkFooter(*docsIn, priorE);
      } catch (...) {
        // Rethrow from checkFooter (may be priorE or footer error)
        throw;
      }
      docsIn->close();
    }

    // Delete temp docs file
    dir_.deleteFile(docsOut_->getName());
    docsOut_ = nullptr;

    // =========================================================================
    // Write file pointers array via DirectMonotonicWriter
    // =========================================================================
    metaOut.writeLong(dataOut->getFilePointer());
    {
      auto filePointersIn =
          dir_.openChecksumInput(filePointersOut_->getName(), lucene::store::IOContext{});
      CodecUtil::checkHeader(*filePointersIn, codecName_ + "FilePointers", VERSION_CURRENT,
                             VERSION_CURRENT);
      std::exception_ptr priorE = nullptr;
      try {
        auto filePointers = lucene::util::packed::DirectMonotonicWriter::getInstance(
            metaOut, *dataOut, totalChunks_ + 1, blockShift_);
        int64_t fp = 0;
        for (int i = 0; i < totalChunks_; ++i) {
          fp += filePointersIn->readVLong();
          filePointers.add(fp);
        }
        if (maxPointer < fp) {
          throw lucene::IOException("File pointers don't add up");
        }
        filePointers.add(maxPointer);
        filePointers.finish();
      } catch (...) {
        priorE = std::current_exception();
      }
      try {
        CodecUtil::checkFooter(*filePointersIn, priorE);
      } catch (...) {
        // Rethrow from checkFooter
        throw;
      }
      filePointersIn->close();
    }

    // Delete temp filePointers file
    dir_.deleteFile(filePointersOut_->getName());
    filePointersOut_ = nullptr;

    // Write final metadata and footer
    metaOut.writeLong(dataOut->getFilePointer());
    metaOut.writeLong(maxPointer);
    CodecUtil::writeFooter(*dataOut);

    dataOut->close();
  } catch (...) {
    if (dataOut) {
      dataOut->close();
    }
    throw;
  }
}

void FieldsIndexWriter::close() {
  try {
    if (docsOut_) {
      docsOut_->close();
    }
  } catch (...) {
    // Ignore
  }
  try {
    if (filePointersOut_) {
      filePointersOut_->close();
    }
  } catch (...) {
    // Ignore
  }

  // Try to delete temp files if they still exist
  if (docsOut_) {
    try {
      dir_.deleteFile(docsOut_->getName());
    } catch (...) {
      // Ignore deletion errors
    }
  }
  if (filePointersOut_) {
    try {
      dir_.deleteFile(filePointersOut_->getName());
    } catch (...) {
      // Ignore deletion errors
    }
  }

  docsOut_ = nullptr;
  filePointersOut_ = nullptr;
}

}  // namespace lucene::codecs::lucene90::compressing
