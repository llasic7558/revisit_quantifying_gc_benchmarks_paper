#include "SegmentInfos.hpp"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>
#include <exception>
#include <memory>
#include <optional>
#include <utility>

#include "../codecs/Codec.hpp"
#include "../codecs/CodecUtil.hpp"
#include "../codecs/SegmentInfoFormat.hpp"
#include "../CorruptIndexException.hpp"
#include "../IOException.hpp"
#include "../store/ChecksumIndexInput.hpp"
#include "../store/DataInput.hpp"
#include "../store/DataOutput.hpp"
#include "../store/Directory.hpp"
#include "../store/IndexOutput.hpp"
#include "../store/IOContext.hpp"
#include "IndexFileNames.hpp"

namespace lucene::index {

// ---------------------------------------------------------------------------
// SegmentInfos construction
// ---------------------------------------------------------------------------

SegmentInfos::SegmentInfos(int indexCreatedVersionMajor)
    : indexCreatedVersionMajor(indexCreatedVersionMajor) {
  if (indexCreatedVersionMajor < 6) {
    throw lucene::IllegalArgumentException(
        "indexCreatedVersionMajor must be >= 6, got: " +
        std::to_string(indexCreatedVersionMajor));
  }
}

// ---------------------------------------------------------------------------
// Accessors
// ---------------------------------------------------------------------------

std::string SegmentInfos::getSegmentsFileName() const {
  return IndexFileNames::fileNameFromGeneration(IndexFileNames::SEGMENTS, "", lastGeneration_);
}

// ---------------------------------------------------------------------------
// Static helpers
// ---------------------------------------------------------------------------

int64_t SegmentInfos::generationFromSegmentsFileName(const std::string& fileName) {
  static const std::string SEG = IndexFileNames::SEGMENTS;
  if (fileName == SEG) {
    return 0;
  } else if (fileName.size() > SEG.size() + 1 &&
             fileName.substr(0, SEG.size()) == SEG &&
             fileName[SEG.size()] == '_') {
    // Base-36 suffix
    const std::string suffix = fileName.substr(SEG.size() + 1);
    return static_cast<int64_t>(std::stoll(suffix, nullptr, 36));
  } else {
    throw lucene::IllegalArgumentException(
        "fileName \"" + fileName + "\" is not a segments file");
  }
}

int64_t SegmentInfos::getLastCommitGeneration(const std::vector<std::string>& files) {
  int64_t max = -1;
  for (const auto& file : files) {
    const std::string& seg = IndexFileNames::SEGMENTS;
    if (file.substr(0, seg.size()) == seg && file != "segments.gen") {
      int64_t gen = generationFromSegmentsFileName(file);
      if (gen > max) max = gen;
    }
  }
  return max;
}

std::string SegmentInfos::getLastCommitSegmentsFileName(const std::vector<std::string>& files) {
  return IndexFileNames::fileNameFromGeneration(
      IndexFileNames::SEGMENTS, "", getLastCommitGeneration(files));
}

// ---------------------------------------------------------------------------
// Read
// ---------------------------------------------------------------------------

std::shared_ptr<SegmentInfos> SegmentInfos::readLatestCommit(
    std::shared_ptr<lucene::store::Directory> directory,
    CodecResolver codecResolver) {
  std::vector<std::string> files = directory->listAll();
  int64_t gen = getLastCommitGeneration(files);
  if (gen < 0) {
    throw lucene::IOException("no segments* file found in directory");
  }
  std::string segFileName =
      IndexFileNames::fileNameFromGeneration(IndexFileNames::SEGMENTS, "", gen);
  return readCommit(directory, segFileName, codecResolver);
}

std::shared_ptr<SegmentInfos> SegmentInfos::readCommit(
    std::shared_ptr<lucene::store::Directory> directory,
    const std::string& segmentFileName,
    CodecResolver codecResolver) {
  int64_t generation = generationFromSegmentsFileName(segmentFileName);
  auto input = directory->openChecksumInput(segmentFileName, lucene::store::IOContext::READ_CTX());
  return readCommit(directory, input, generation, codecResolver);
}

std::shared_ptr<SegmentInfos> SegmentInfos::readCommit(
    std::shared_ptr<lucene::store::Directory> directory,
    std::shared_ptr<lucene::store::ChecksumIndexInput> input,
    int64_t generation,
    CodecResolver codecResolver) {
  using namespace lucene::codecs;

  std::exception_ptr priorE;
  int format = -1;
  auto infos = std::make_shared<SegmentInfos>();

  try {
    // Read the leading magic int explicitly so we can throw IndexFormatTooOldException.
    int magic = CodecUtil::readBEInt(*input);
    if (magic != CodecUtil::CODEC_MAGIC) {
      throw lucene::CorruptIndexException(
          "codec header mismatch: actual header=" + std::to_string(magic) +
          " vs expected header=" + std::to_string(CodecUtil::CODEC_MAGIC));
    }

    // checkHeaderNoMagic reads codec name + version.
    format = CodecUtil::checkHeaderNoMagic(*input, "segments", VERSION_70, VERSION_CURRENT);

    // 16-byte per-commit ID
    input->readBytes(infos->id.data(), static_cast<size_t>(CodecUtil::ID_LENGTH));

    // Index-header suffix = Long.toString(generation, 36)
    std::string genStr;
    {
      // generate base-36 generation string the same way Java does
      if (generation == 0) {
        genStr = "0";
      } else {
        // convert generation to base-36
        int64_t g = generation;
        while (g > 0) {
          int digit = static_cast<int>(g % 36);
          genStr = static_cast<char>(digit < 10 ? '0' + digit : 'a' + digit - 10) + genStr;
          g /= 36;
        }
      }
    }
    CodecUtil::checkIndexHeaderSuffix(*input, genStr);

    // LuceneVersion
    int lvMajor = input->readVInt();
    int lvMinor = input->readVInt();
    int lvBugfix = input->readVInt();
    infos->luceneVersion = std::to_string(lvMajor) + "." +
                           std::to_string(lvMinor) + "." +
                           std::to_string(lvBugfix);

    // indexCreatedVersionMajor
    int indexCreatedVersion = input->readVInt();
    if (lvMajor < indexCreatedVersion) {
      throw lucene::CorruptIndexException(
          "Creation version [" + std::to_string(indexCreatedVersion) +
          ".x] can't be greater than the version that wrote the segment infos: [" +
          infos->luceneVersion + "]");
    }

    infos->indexCreatedVersionMajor = indexCreatedVersion;
    infos->generation_ = generation;
    infos->lastGeneration_ = generation;

    parseSegmentInfos(directory, *input, *infos, format, codecResolver);

  } catch (...) {
    priorE = std::current_exception();
  }

  // Always validate footer (throws if corrupt, re-throws priorE if set).
  CodecUtil::checkFooter(*input, priorE);

  return infos;
}

void SegmentInfos::parseSegmentInfos(
    std::shared_ptr<lucene::store::Directory> directory,
    lucene::store::DataInput& input,
    SegmentInfos& infos,
    int format,
    CodecResolver codecResolver) {
  using namespace lucene::codecs;

  infos.version = CodecUtil::readBELong(input);

  if (format > VERSION_70) {
    infos.counter = input.readVLong();
  } else {
    infos.counter = static_cast<int64_t>(CodecUtil::readBEInt(input));
  }

  int numSegments = CodecUtil::readBEInt(input);
  if (numSegments < 0) {
    throw lucene::CorruptIndexException("invalid segment count: " + std::to_string(numSegments));
  }

  if (numSegments > 0) {
    int msLvMajor = input.readVInt();
    int msLvMinor = input.readVInt();
    int msLvBugfix = input.readVInt();
    infos.minSegmentLuceneVersion = std::to_string(msLvMajor) + "." +
                                     std::to_string(msLvMinor) + "." +
                                     std::to_string(msLvBugfix);
  }

  for (int seg = 0; seg < numSegments; seg++) {
    std::string segName = input.readString();

    // 16-byte segment ID
    std::array<uint8_t, 16> segmentID{};
    input.readBytes(segmentID.data(), 16);

    // Codec name
    std::string codecName = input.readString();
    std::shared_ptr<lucene::codecs::Codec> codec;
    if (codecResolver) {
      codec = codecResolver(codecName);
    }
    // codec may be nullptr — callers deal with it (Task 5 will wire real codec)
    // TODO(Phase 2 Task 5): real codec registry via Codec::forName(codecName)

    // Read per-segment info from its .si file using codec.segmentInfoFormat().read().
    // For now (Task 4), we create a placeholder SegmentInfo with what we know from
    // the segments_N file. The full .si parsing is Task 5.
    // We still need maxDoc — read the remaining fields first, then build the object.

    int64_t delGen = CodecUtil::readBELong(input);
    int delCount = CodecUtil::readBEInt(input);
    int64_t fieldInfosGen = CodecUtil::readBELong(input);
    int64_t dvGen = CodecUtil::readBELong(input);
    int softDelCount = (format > VERSION_72) ? CodecUtil::readBEInt(input) : 0;

    // SegmentCommitInfo ID (VERSION_86+)
    std::optional<std::array<uint8_t, 16>> sciId;
    if (format > VERSION_74) {
      uint8_t marker = input.readByte();
      if (marker == 1) {
        std::array<uint8_t, 16> sid{};
        input.readBytes(sid.data(), 16);
        sciId = sid;
      } else if (marker == 0) {
        sciId = std::nullopt;
      } else {
        throw lucene::CorruptIndexException(
            "invalid SegmentCommitInfo ID marker: " + std::to_string(marker));
      }
    }

    std::set<std::string> fiFiles = input.readSetOfStrings();

    int numDVFields = CodecUtil::readBEInt(input);
    std::map<int, std::set<std::string>> dvUpdateFiles;
    for (int i = 0; i < numDVFields; i++) {
      int fieldNum = CodecUtil::readBEInt(input);
      std::set<std::string> fset = input.readSetOfStrings();
      dvUpdateFiles[fieldNum] = std::move(fset);
    }

    // Build a SegmentInfo placeholder. maxDoc is unknown until .si is parsed (Task 5).
    // We store -1 and leave it for the codec to fill in.
    SegmentInfo::Version unknownVer{9, 7, 0};
    auto si = std::make_shared<SegmentInfo>(
        directory,
        unknownVer,           // version (will be overwritten by .si read in Task 5)
        unknownVer,           // minVersion
        segName,
        -1,                   // maxDoc unknown — set via setMaxDoc after .si parse
        false,                // isCompoundFile (from .si)
        codec,
        std::map<std::string, std::string>{},
        segmentID,
        std::map<std::string, std::string>{}
    );

    // If we have a codec, use it to read the full .si file.
    if (codec) {
      // Convert array<uint8_t,16> to vector<uint8_t> for SegmentInfoFormat::read signature.
      std::vector<uint8_t> segIDVec(segmentID.begin(), segmentID.end());
      auto siFromFile =
          codec->segmentInfoFormat()->read(directory, segName, segIDVec,
                                           lucene::store::IOContext::READ_CTX());
      // Replace placeholder with real SegmentInfo from .si
      si = siFromFile;
      si->setCodec(codec);
    }
    // When codec is null (no resolver), si has maxDoc=-1; validation skipped for Task 4.

    // Validate that the segment version is >= minSegmentLuceneVersion recorded in the commit.
    if (!infos.minSegmentLuceneVersion.empty()) {
      SegmentInfo::Version minSV{};
      int matched = std::sscanf(infos.minSegmentLuceneVersion.c_str(), "%d.%d.%d",
                                &minSV.major, &minSV.minor, &minSV.bugfix);
      if (matched == 3) {
        const SegmentInfo::Version& segVer = si->getVersion();
        if (!segVer.onOrAfter(minSV)) {
          throw lucene::CorruptIndexException(
              "segments file recorded minSegmentLuceneVersion=" +
              infos.minSegmentLuceneVersion +
              " that is newer than segment's version=" + segVer.toString() +
              " for segment=" + segName);
        }
      }
    }

    auto sci = std::make_shared<SegmentCommitInfo>(
        si, delCount, softDelCount, delGen, fieldInfosGen, dvGen, sciId);
    sci->setFieldInfosFiles(fiFiles);
    sci->setDocValuesUpdatesFiles(dvUpdateFiles);
    infos.add(sci);
  }

  infos.userData = input.readMapOfStrings();
}

// ---------------------------------------------------------------------------
// Write
// ---------------------------------------------------------------------------

void SegmentInfos::write(lucene::store::IndexOutput& out) const {
  using namespace lucene::codecs;

  // Build generation string (base 36)
  std::string genStr;
  if (generation_ <= 0) {
    genStr = "0";
  } else {
    int64_t g = generation_;
    while (g > 0) {
      int digit = static_cast<int>(g % 36);
      genStr = static_cast<char>(digit < 10 ? '0' + digit : 'a' + digit - 10) + genStr;
      g /= 36;
    }
  }

  // Random 16-byte ID (use the stored id_)
  CodecUtil::writeIndexHeader(out, "segments", VERSION_CURRENT, id.data(), genStr);

  // LuceneVersion — parse back or use defaults
  {
    // Parse luceneVersion string "major.minor.bugfix"
    int lMaj = 9, lMin = 7, lBug = 0;
    if (!luceneVersion.empty()) {
      int matched = std::sscanf(luceneVersion.c_str(), "%d.%d.%d", &lMaj, &lMin, &lBug);
      if (matched != 3) {
        throw lucene::IOException("malformed luceneVersion: " + luceneVersion);
      }
    }
    out.writeVInt(lMaj);
    out.writeVInt(lMin);
    out.writeVInt(lBug);
  }

  out.writeVInt(indexCreatedVersionMajor);

  CodecUtil::writeBELong(out, version);
  out.writeVLong(counter);
  CodecUtil::writeBEInt(out, size());

  if (size() > 0) {
    // Find min segment version
    SegmentInfo::Version minSV{999, 999, 999};
    for (const auto& sci : segments) {
      const auto& sv = sci->info->getVersion();
      if (!sv.onOrAfter(minSV)) {
        minSV = sv;
      }
    }
    out.writeVInt(minSV.major);
    out.writeVInt(minSV.minor);
    out.writeVInt(minSV.bugfix);
  }

  for (const auto& sci : segments) {
    const auto& si = *sci->info;
    out.writeString(si.getName());

    const auto& segID = si.getId();
    out.writeBytes(segID.data(), static_cast<size_t>(CodecUtil::ID_LENGTH));

    // Codec name — may be empty string if no codec (stub)
    std::string cname;
    if (si.getCodec()) cname = si.getCodec()->getName();
    out.writeString(cname);

    CodecUtil::writeBELong(out, sci->getDelGen());
    CodecUtil::writeBEInt(out, sci->getDelCount());
    CodecUtil::writeBELong(out, sci->getFieldInfosGen());
    CodecUtil::writeBELong(out, sci->getDocValuesGen());
    CodecUtil::writeBEInt(out, sci->getSoftDelCount());

    // SCI ID
    const auto& sciId = sci->getId();
    if (sciId.has_value()) {
      out.writeByte(static_cast<uint8_t>(1));
      out.writeBytes(sciId.value().data(), static_cast<size_t>(CodecUtil::ID_LENGTH));
    } else {
      out.writeByte(static_cast<uint8_t>(0));
    }

    out.writeSetOfStrings(sci->getFieldInfosFiles());

    const auto& dvFiles = sci->getDocValuesUpdatesFiles();
    CodecUtil::writeBEInt(out, static_cast<int32_t>(dvFiles.size()));
    for (const auto& [fieldNum, fset] : dvFiles) {
      CodecUtil::writeBEInt(out, fieldNum);
      out.writeSetOfStrings(fset);
    }
  }

  out.writeMapOfStrings(userData);
  CodecUtil::writeFooter(out);
}

void SegmentInfos::write(std::shared_ptr<lucene::store::Directory> directory) {
  int64_t nextGen = (generation_ == -1) ? 1 : generation_ + 1;
  generation_ = nextGen;

  std::string pendingName =
      IndexFileNames::fileNameFromGeneration(IndexFileNames::PENDING_SEGMENTS, "", nextGen);

  auto out = directory->createOutput(pendingName, lucene::store::IOContext::DEFAULT_CTX());
  write(*out);
  out->close();
  // Note: full commit (sync + rename) omitted — not needed for read-side tests.
}

}  // namespace lucene::index
