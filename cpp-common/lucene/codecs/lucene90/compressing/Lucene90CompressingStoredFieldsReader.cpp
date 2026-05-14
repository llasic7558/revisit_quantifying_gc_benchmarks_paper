// C++ port of org.apache.lucene.codecs.lucene90.compressing.Lucene90CompressingStoredFieldsReader
// (Lucene 9.7.0).  Read-side only.
//
// Phase 2 Task 23.

#include "Lucene90CompressingStoredFieldsReader.hpp"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <stdexcept>
#include <memory>
#include <utility>

#include "FieldsIndexReader.hpp"
#include "LZ4.hpp"
#include "DeflateDecompressor.hpp"
#include "StoredFieldsInts.hpp"
#include "../../CodecUtil.hpp"
#include "../../../index/FieldInfos.hpp"
#include "../../../index/FieldInfo.hpp"
#include "../../../index/IndexFileNames.hpp"
#include "../../../index/SegmentInfo.hpp"
#include "../../../index/StoredFieldVisitor.hpp"
#include "../../../store/ByteArrayDataInput.hpp"
#include "../../../store/ChecksumIndexInput.hpp"
#include "../../../store/DataInput.hpp"
#include "../../../store/Directory.hpp"
#include "../../../store/IndexInput.hpp"
#include "../../../store/IOContext.hpp"
#include "../../../IOException.hpp"

namespace lucene::codecs::lucene90::compressing {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

Lucene90CompressingStoredFieldsReader::Lucene90CompressingStoredFieldsReader(
    lucene::store::Directory& d,
    const lucene::index::SegmentInfo& si,
    const std::string& segmentSuffix,
    const lucene::index::FieldInfos& fn,
    const lucene::store::IOContext& context,
    const std::string& formatName,
    CompressionMode compressionMode)
    : version_(0),
      chunkSize_(0),
      numDocs_(si.maxDoc()),
      maxPointer_(0),
      numChunks_(0),
      numDirtyChunks_(0),
      numDirtyDocs_(0),
      closed_(false),
      compressionMode_(compressionMode),
      fieldInfos_(&fn) {
  const std::string segment = si.getName();

  // -------------------------------------------------------------------------
  // Open the .fdt data file
  // -------------------------------------------------------------------------
  const std::string fdtName =
      lucene::index::IndexFileNames::segmentFileName(segment, segmentSuffix, FIELDS_EXTENSION);
  fieldsStream_ = d.openInput(fdtName, context);

  version_ = lucene::codecs::CodecUtil::checkIndexHeader(
      *fieldsStream_,
      formatName,
      VERSION_START,
      VERSION_CURRENT,
      si.getId().data(),
      segmentSuffix);

  // Cheap structural check on checksum footer
  lucene::codecs::CodecUtil::retrieveChecksum(*fieldsStream_);

  // -------------------------------------------------------------------------
  // Open the .fdm metadata file
  // -------------------------------------------------------------------------
  const std::string fdmName =
      lucene::index::IndexFileNames::segmentFileName(segment, segmentSuffix, META_EXTENSION);
  auto metaIn = d.openChecksumInput(fdmName, lucene::store::IOContext{});

  lucene::codecs::CodecUtil::checkIndexHeader(
      *metaIn,
      std::string(INDEX_CODEC_NAME) + "Meta",
      META_VERSION_START,
      version_,
      si.getId().data(),
      segmentSuffix);

  chunkSize_ = metaIn->readVInt();

  // -------------------------------------------------------------------------
  // Open .fdx index (via FieldsIndexReader which also reads meta from metaIn)
  // -------------------------------------------------------------------------
  auto fieldsIndexReader = std::make_unique<FieldsIndexReader>(
      d,
      segment,
      segmentSuffix,
      INDEX_EXTENSION,
      INDEX_CODEC_NAME,
      si.getId().data(),
      *metaIn);

  maxPointer_ = fieldsIndexReader->getMaxPointer();
  indexReader_ = std::move(fieldsIndexReader);

  // -------------------------------------------------------------------------
  // Read dirty chunk statistics
  // -------------------------------------------------------------------------
  numChunks_      = metaIn->readVLong();
  numDirtyChunks_ = metaIn->readVLong();
  numDirtyDocs_   = metaIn->readVLong();

  if (numChunks_ < numDirtyChunks_) {
    throw lucene::IOException(
        std::string("Corrupt: numChunks=") + std::to_string(numChunks_) +
        " < numDirtyChunks=" + std::to_string(numDirtyChunks_));
  }
  if ((numDirtyChunks_ == 0) != (numDirtyDocs_ == 0)) {
    throw lucene::IOException(
        std::string("Corrupt: numDirtyChunks=") + std::to_string(numDirtyChunks_) +
        ", numDirtyDocs=" + std::to_string(numDirtyDocs_));
  }
  if (numDirtyDocs_ < numDirtyChunks_) {
    throw lucene::IOException(
        std::string("Corrupt: numDirtyDocs=") + std::to_string(numDirtyDocs_) +
        " < numDirtyChunks=" + std::to_string(numDirtyChunks_));
  }

  lucene::codecs::CodecUtil::checkFooter(*metaIn);
  metaIn->close();
}

// ---------------------------------------------------------------------------
// Private clone constructor
// ---------------------------------------------------------------------------

Lucene90CompressingStoredFieldsReader::Lucene90CompressingStoredFieldsReader(
    const Lucene90CompressingStoredFieldsReader& src,
    bool /*tag*/)
    : version_(src.version_),
      chunkSize_(src.chunkSize_),
      numDocs_(src.numDocs_),
      maxPointer_(src.maxPointer_),
      numChunks_(src.numChunks_),
      numDirtyChunks_(src.numDirtyChunks_),
      numDirtyDocs_(src.numDirtyDocs_),
      closed_(false),
      compressionMode_(src.compressionMode_),
      fieldInfos_(src.fieldInfos_),
      fieldsStream_(std::dynamic_pointer_cast<lucene::store::IndexInput>(
          src.fieldsStream_->clone())) {
  // FieldsIndexReader is not yet cloneable — we share the same underlying
  // IndexInput via the FieldsIndexReader; for clone() we recreate it via
  // a new IndexInput clone inside FieldsIndexReader.
  // For now: not used in the smoke test path.
  // TODO(Phase 2 Task 24): implement FieldsIndexReader clone support.
}

Lucene90CompressingStoredFieldsReader::~Lucene90CompressingStoredFieldsReader() {
  if (!closed_) {
    try { close(); } catch (...) {}
  }
}

// ---------------------------------------------------------------------------
// StoredFieldsReader interface
// ---------------------------------------------------------------------------

void Lucene90CompressingStoredFieldsReader::close() {
  if (!closed_) {
    if (indexReader_) indexReader_->close();
    if (fieldsStream_) fieldsStream_->close();
    closed_ = true;
  }
}

std::shared_ptr<lucene::codecs::StoredFieldsReader>
Lucene90CompressingStoredFieldsReader::clone() const {
  // Simple clone: return a new reader sharing the same field infos but
  // with a cloned fieldsStream.
  return std::shared_ptr<Lucene90CompressingStoredFieldsReader>(
      new Lucene90CompressingStoredFieldsReader(*this, false));
}

void Lucene90CompressingStoredFieldsReader::checkIntegrity() {
  indexReader_->checkIntegrity();
  lucene::codecs::CodecUtil::checksumEntireFile(*fieldsStream_);
}

// ---------------------------------------------------------------------------
// Numeric decoders (static helpers)
// ---------------------------------------------------------------------------

float Lucene90CompressingStoredFieldsReader::readZFloat(lucene::store::DataInput& in) {
  int b = static_cast<uint8_t>(in.readByte());
  if (b == 0xFF) {
    // full 4-byte float
    int32_t bits = in.readInt();
    float v;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
  } else if ((b & 0x80) != 0) {
    // small integer [-1..125]
    return static_cast<float>((b & 0x7F) - 1);
  } else {
    // positive float: 3 more bytes
    int16_t hi16 = in.readShort();
    int lo8      = static_cast<uint8_t>(in.readByte());
    int32_t bits = (b << 24) | ((static_cast<uint16_t>(hi16)) << 8) | lo8;
    float v;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
  }
}

double Lucene90CompressingStoredFieldsReader::readZDouble(lucene::store::DataInput& in) {
  int b = static_cast<uint8_t>(in.readByte());
  if (b == 0xFF) {
    // full 8-byte double
    int64_t bits = in.readLong();
    double v;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
  } else if (b == 0xFE) {
    // float
    int32_t bits = in.readInt();
    float f;
    std::memcpy(&f, &bits, sizeof(f));
    return static_cast<double>(f);
  } else if ((b & 0x80) != 0) {
    // small integer [-1..124]
    return static_cast<double>((b & 0x7F) - 1);
  } else {
    // positive double: 6 more bytes
    int32_t mid32     = in.readInt();
    int16_t lo16      = in.readShort();
    int lo8           = static_cast<uint8_t>(in.readByte());
    int64_t bits =
        (static_cast<int64_t>(b) << 56)
        | ((static_cast<int64_t>(static_cast<uint32_t>(mid32))) << 24)
        | ((static_cast<int64_t>(static_cast<uint16_t>(lo16))) << 8)
        | static_cast<int64_t>(lo8);
    double v;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
  }
}

int64_t Lucene90CompressingStoredFieldsReader::readTLong(lucene::store::DataInput& in) {
  int header = static_cast<uint8_t>(in.readByte());
  int64_t bits = header & 0x1F;
  if ((header & 0x20) != 0) {
    bits |= in.readVLong() << 5;
  }
  // zigzag decode
  int64_t l = static_cast<int64_t>(
      (static_cast<uint64_t>(bits) >> 1) ^ -(bits & 1));

  switch (header & DAY_ENCODING) {
    case SECOND_ENCODING: l *= SECOND; break;
    case HOUR_ENCODING:   l *= HOUR;   break;
    case DAY_ENCODING:    l *= DAY;    break;
    case 0: /* uncompressed */ break;
    default:
      throw std::runtime_error("readTLong: unexpected encoding");
  }
  return l;
}

// ---------------------------------------------------------------------------
// readField / skipField
// ---------------------------------------------------------------------------

void Lucene90CompressingStoredFieldsReader::readField(
    lucene::store::DataInput& in,
    lucene::index::StoredFieldVisitor& visitor,
    const lucene::index::FieldInfo& info,
    int bits) {
  switch (bits & TYPE_MASK) {
    case BYTE_ARR: {
      int length = in.readVInt();
      std::vector<uint8_t> data(length);
      in.readBytes(data.data(), length);
      visitor.binaryField(info, data);
      break;
    }
    case STRING: {
      visitor.stringField(info, in.readString());
      break;
    }
    case NUMERIC_INT: {
      visitor.intField(info, in.readZInt());
      break;
    }
    case NUMERIC_FLOAT: {
      visitor.floatField(info, readZFloat(in));
      break;
    }
    case NUMERIC_LONG: {
      visitor.longField(info, readTLong(in));
      break;
    }
    case NUMERIC_DOUBLE: {
      visitor.doubleField(info, readZDouble(in));
      break;
    }
    default:
      throw std::runtime_error(
          std::string("readField: unknown type bits=") +
          std::to_string(bits & TYPE_MASK));
  }
}

void Lucene90CompressingStoredFieldsReader::skipField(
    lucene::store::DataInput& in,
    int bits) {
  switch (bits & TYPE_MASK) {
    case BYTE_ARR:
    case STRING: {
      int length = in.readVInt();
      in.skipBytes(static_cast<size_t>(length));
      break;
    }
    case NUMERIC_INT:
      in.readZInt();
      break;
    case NUMERIC_FLOAT:
      readZFloat(in);
      break;
    case NUMERIC_LONG:
      readTLong(in);
      break;
    case NUMERIC_DOUBLE:
      readZDouble(in);
      break;
    default:
      throw std::runtime_error(
          std::string("skipField: unknown type bits=") +
          std::to_string(bits & TYPE_MASK));
  }
}

// ---------------------------------------------------------------------------
// Chunk reading helpers
// ---------------------------------------------------------------------------

void Lucene90CompressingStoredFieldsReader::seekToChunk(int docID) {
  // Seek to the start of the chunk containing docID
  const int64_t startPtr = indexReader_->getStartPointer(docID);
  fieldsStream_->seek(startPtr);

  // Read chunk header
  const int docBase = fieldsStream_->readVInt();
  const int token   = fieldsStream_->readVInt();
  const int chunkDocs  = token >> 2;
  const bool sliced    = (token & 1) != 0;

  if (docID < docBase || docID >= docBase + chunkDocs || docBase + chunkDocs > numDocs_) {
    throw lucene::IOException(
        std::string("Corrupt chunk: docID=") + std::to_string(docID) +
        ", docBase=" + std::to_string(docBase) +
        ", chunkDocs=" + std::to_string(chunkDocs) +
        ", numDocs=" + std::to_string(numDocs_));
  }

  blockState_.docBase   = docBase;
  blockState_.chunkDocs = chunkDocs;
  blockState_.sliced    = sliced;

  // Ensure vectors are large enough
  if (static_cast<int>(blockState_.offsets.size()) < chunkDocs + 1) {
    blockState_.offsets.resize(chunkDocs + 1, 0);
  }
  if (static_cast<int>(blockState_.numStoredFields.size()) < chunkDocs) {
    blockState_.numStoredFields.resize(chunkDocs, 0);
  }
  blockState_.offsets[0] = 0;

  if (chunkDocs == 1) {
    blockState_.numStoredFields[0] = fieldsStream_->readVInt();
    blockState_.offsets[1]         = fieldsStream_->readVInt();
  } else {
    StoredFieldsInts::readInts(*fieldsStream_, chunkDocs,
                               blockState_.numStoredFields, 0);
    StoredFieldsInts::readInts(*fieldsStream_, chunkDocs,
                               blockState_.offsets, 1);
    // offsets[1..chunkDocs] currently hold per-doc lengths; prefix-sum them
    for (int i = 0; i < chunkDocs; ++i) {
      blockState_.offsets[i + 1] += blockState_.offsets[i];
    }

    // Validate: only docs with zero stored fields may have zero length
    for (int i = 0; i < chunkDocs; ++i) {
      const int64_t len    = blockState_.offsets[i + 1] - blockState_.offsets[i];
      const int64_t nf     = blockState_.numStoredFields[i];
      if ((len == 0) != (nf == 0)) {
        throw lucene::IOException(
            std::string("Corrupt: len=") + std::to_string(len) +
            ", numStoredFields=" + std::to_string(nf));
      }
    }
  }

  blockState_.startPointer = fieldsStream_->getFilePointer();
}

Lucene90CompressingStoredFieldsReader::DocData
Lucene90CompressingStoredFieldsReader::getDocData(int docID) {
  const int index  = docID - blockState_.docBase;
  const int offset = static_cast<int>(blockState_.offsets[index]);
  const int length = static_cast<int>(blockState_.offsets[index + 1]) - offset;
  const int totalLength = static_cast<int>(blockState_.offsets[blockState_.chunkDocs]);
  const int nsf = static_cast<int>(blockState_.numStoredFields[index]);

  if (length == 0) {
    // Empty document
    return {nullptr, 0, nsf};
  }

  // Decompress the chunk / slice
  fieldsStream_->seek(blockState_.startPointer);

  if (compressionMode_ == CompressionMode::BEST_SPEED) {
    // -----------------------------------------------------------------------
    // LZ4 with preset dictionary (LZ4WithPresetDictDecompressor)
    // -----------------------------------------------------------------------
    // On-disk: VInt(dictLength), VInt(blockLength),
    //          compressed_dict_len (VInt, discarded), then block compressed lengths,
    //          then concatenated compressed data.
    // We decompress lazily: only the sub-blocks we need.

    const int dictLength  = fieldsStream_->readVInt();
    const int blockLength = fieldsStream_->readVInt();

    // Read all sub-block compressed lengths
    // (numBlocks sub-blocks of blockLength bytes each, after the dict)
    std::vector<int> compressedLengths;
    compressedLengths.reserve((totalLength / blockLength) + 2);
    /* compressed dict length */ fieldsStream_->readVInt();  // unused
    int tl = dictLength;
    while (tl < totalLength) {
      compressedLengths.push_back(fieldsStream_->readVInt());
      tl += blockLength;
    }

    // Allocate buffer for dict + one block
    const int bufSize = dictLength + blockLength;
    decompBuf_.resize(bufSize + length);

    // Decompress the dictionary
    if (dictLength > 0) {
      LZ4::decompress(*fieldsStream_, dictLength, decompBuf_.data(), 0);
    }

    // Skip blocks that come entirely before `offset`
    int offsetInBlock = dictLength;
    int skipBytes     = 0;
    int blkIdx        = 0;
    if (offset >= dictLength) {
      while (blkIdx < static_cast<int>(compressedLengths.size()) &&
             offsetInBlock + blockLength < offset) {
        skipBytes     += compressedLengths[blkIdx];
        offsetInBlock += blockLength;
        ++blkIdx;
      }
      if (skipBytes > 0) {
        fieldsStream_->skipBytes(static_cast<size_t>(skipBytes));
      }
    }

    // Accumulate decompressed output starting at offsetInBytesRef into dest
    // We need exactly `length` bytes from [offset, offset+length)
    std::vector<uint8_t> out;
    out.reserve(length);

    if (offset < dictLength) {
      // Dict contains some needed bytes
      int dictBytesToCopy = std::min(dictLength - offset, length);
      out.insert(out.end(),
                 decompBuf_.begin() + offset,
                 decompBuf_.begin() + offset + dictBytesToCopy);
    }

    // Decompress sub-blocks until we have `length` bytes
    while (static_cast<int>(out.size()) < length) {
      const int bytesToDecompress = std::min(blockLength, offset + length - offsetInBlock);
      LZ4::decompress(*fieldsStream_, bytesToDecompress,
                      decompBuf_.data() + dictLength, 0);
      const int copyStart = (offsetInBlock < offset) ? offset - offsetInBlock : 0;
      const int copyLen   = std::min(bytesToDecompress - copyStart,
                                     length - static_cast<int>(out.size()));
      out.insert(out.end(),
                 decompBuf_.begin() + dictLength + copyStart,
                 decompBuf_.begin() + dictLength + copyStart + copyLen);
      offsetInBlock += blockLength;
    }

    blockState_.bytes = std::move(out);

  } else {
    // -----------------------------------------------------------------------
    // Deflate with preset dictionary (DeflateDecompressor)
    // -----------------------------------------------------------------------
    DeflateDecompressor deflate;
    if (blockState_.sliced) {
      // Sliced: decompress in chunkSize_ windows, accumulate
      std::vector<uint8_t> full;
      full.reserve(totalLength);
      for (int decompressed = 0; decompressed < totalLength; ) {
        const int toDecompress = std::min(totalLength - decompressed, chunkSize_);
        const int prevSz = static_cast<int>(full.size());
        full.resize(prevSz + toDecompress);
        deflate.decompress(*fieldsStream_, toDecompress, 0, toDecompress,
                           full.data(), prevSz);
        decompressed += toDecompress;
      }
      // Extract [offset, offset+length)
      blockState_.bytes.assign(full.begin() + offset, full.begin() + offset + length);
    } else {
      blockState_.bytes.resize(length);
      deflate.decompress(*fieldsStream_, totalLength, offset, length,
                         blockState_.bytes.data(), 0);
    }
  }

  return {blockState_.bytes.data(), length, nsf};
}

// ---------------------------------------------------------------------------
// visitDocument
// ---------------------------------------------------------------------------

void Lucene90CompressingStoredFieldsReader::visitDocument(
    int docID,
    lucene::index::StoredFieldVisitor& visitor) {
  if (docID < 0 || docID >= numDocs_) {
    throw std::out_of_range(
        std::string("docID=") + std::to_string(docID) + " out of range");
  }

  if (!blockState_.contains(docID)) {
    seekToChunk(docID);
  }

  const DocData doc = getDocData(docID);

  if (doc.length == 0) {
    // Empty document — nothing to visit
    return;
  }

  lucene::store::ByteArrayDataInput docIn(doc.bytes, 0, doc.length);

  for (int fieldIDX = 0; fieldIDX < doc.numStoredFields; ++fieldIDX) {
    const int64_t infoAndBits = docIn.readVLong();
    const int fieldNumber     = static_cast<int>(infoAndBits >> TYPE_BITS);
    const lucene::index::FieldInfo* fieldInfo = fieldInfos_->fieldInfo(fieldNumber);

    if (fieldInfo == nullptr) {
      throw lucene::IOException(
          std::string("Unknown field number ") + std::to_string(fieldNumber));
    }

    const int bits = static_cast<int>(infoAndBits & TYPE_MASK);

    switch (visitor.needsField(*fieldInfo)) {
      case lucene::index::StoredFieldVisitor::Status::YES:
        readField(docIn, visitor, *fieldInfo, bits);
        break;
      case lucene::index::StoredFieldVisitor::Status::NO:
        if (fieldIDX == doc.numStoredFields - 1) {
          // Last field: don't skip, just return (Java does the same)
          return;
        }
        skipField(docIn, bits);
        break;
      case lucene::index::StoredFieldVisitor::Status::STOP:
        return;
    }
  }
}

}  // namespace lucene::codecs::lucene90::compressing
