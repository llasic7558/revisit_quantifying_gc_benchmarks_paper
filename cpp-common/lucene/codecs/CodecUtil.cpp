#include "CodecUtil.hpp"

#include <cstring>
#include <vector>
#include <exception>
#include <memory>

#include "../CorruptIndexException.hpp"
#include "../IOException.hpp"
#include "../store/BufferedChecksumIndexInput.hpp"
#include "../store/ChecksumIndexInput.hpp"
#include "../store/DataInput.hpp"
#include "../store/DataOutput.hpp"
#include "../store/IndexInput.hpp"
#include "../store/IndexOutput.hpp"

namespace lucene::codecs {

int CodecUtil::headerLength(const std::string& codec) {
  return 9 + static_cast<int>(codec.size());
}

int CodecUtil::indexHeaderLength(const std::string& codec, const std::string& suffix) {
  return headerLength(codec) + ID_LENGTH + 1 + static_cast<int>(suffix.size());
}

void CodecUtil::writeHeader(lucene::store::DataOutput& out, const std::string& codec,
                             int version) {
  if (codec.size() >= 128) {
    throw lucene::IllegalArgumentException(
        "codec must be simple ASCII, less than 128 characters in length [got " + codec + "]");
  }
  writeBEInt(out, CODEC_MAGIC);
  out.writeString(codec);
  writeBEInt(out, version);
}

void CodecUtil::writeIndexHeader(lucene::store::DataOutput& out, const std::string& codec,
                                  int version, const uint8_t* id16, const std::string& suffix) {
  writeHeader(out, codec, version);
  out.writeBytes(id16, ID_LENGTH);
  if (suffix.size() >= 256) {
    throw lucene::IllegalArgumentException(
        "suffix must be simple ASCII, less than 256 characters in length [got " + suffix + "]");
  }
  out.writeByte(static_cast<uint8_t>(suffix.size()));
  if (!suffix.empty()) {
    out.writeBytes(reinterpret_cast<const uint8_t*>(suffix.data()), suffix.size());
  }
}

void CodecUtil::writeFooter(lucene::store::IndexOutput& out) {
  writeBEInt(out, FOOTER_MAGIC);
  writeBEInt(out, 0);  // algorithmID
  // CRC32 is 32-bit but stored in a 64-bit long (BE) for forward compat.
  writeBELong(out, out.getChecksum());
}

int CodecUtil::checkHeader(lucene::store::DataInput& in, const std::string& codec, int minVersion,
                            int maxVersion) {
  int actualHeader = readBEInt(in);
  if (actualHeader != CODEC_MAGIC) {
    throw lucene::CorruptIndexException(
        "codec header mismatch: actual header=" + std::to_string(actualHeader) +
        " vs expected header=" + std::to_string(CODEC_MAGIC));
  }
  std::string actualCodec = in.readString();
  if (actualCodec != codec) {
    throw lucene::CorruptIndexException(
        "codec mismatch: actual codec=" + actualCodec + " vs expected codec=" + codec);
  }
  int actualVersion = readBEInt(in);
  if (actualVersion < minVersion) {
    throw lucene::IndexFormatTooOldException(
        "Format version is older than supported: " + std::to_string(actualVersion) +
        " (minimum=" + std::to_string(minVersion) + ", maximum=" + std::to_string(maxVersion) +
        ")");
  }
  if (actualVersion > maxVersion) {
    throw lucene::IndexFormatTooNewException(
        "Format version is newer than supported: " + std::to_string(actualVersion) +
        " (minimum=" + std::to_string(minVersion) + ", maximum=" + std::to_string(maxVersion) +
        ")");
  }
  return actualVersion;
}

int CodecUtil::checkIndexHeader(lucene::store::DataInput& in, const std::string& codec,
                                 int minVersion, int maxVersion, const uint8_t* expectedID16,
                                 const std::string& expectedSuffix) {
  int version = checkHeader(in, codec, minVersion, maxVersion);

  // ID
  std::array<uint8_t, ID_LENGTH> actualID{};
  in.readBytes(actualID.data(), ID_LENGTH);
  if (std::memcmp(actualID.data(), expectedID16, ID_LENGTH) != 0) {
    throw lucene::CorruptIndexException("file mismatch: file IDs do not match");
  }

  // Suffix
  int suffixLen = static_cast<int>(in.readByte());
  std::string actualSuffix(suffixLen, '\0');
  if (suffixLen > 0) {
    in.readBytes(reinterpret_cast<uint8_t*>(&actualSuffix[0]), suffixLen);
  }
  if (actualSuffix != expectedSuffix) {
    throw lucene::CorruptIndexException(
        "file mismatch: expected suffix=" + expectedSuffix + " actual suffix=" + actualSuffix);
  }

  return version;
}

int64_t CodecUtil::checkFooter(lucene::store::ChecksumIndexInput& in) {
  // validateFooter
  int64_t remaining = in.length() - in.getFilePointer();
  if (remaining != FOOTER_LENGTH) {
    throw lucene::CorruptIndexException(
        "misplaced codec footer: remaining=" + std::to_string(remaining) +
        ", expected=" + std::to_string(FOOTER_LENGTH));
  }
  int magic = readBEInt(in);
  if (magic != FOOTER_MAGIC) {
    throw lucene::CorruptIndexException(
        "codec footer mismatch: actual=" + std::to_string(magic) +
        " vs expected=" + std::to_string(FOOTER_MAGIC));
  }
  int algorithmID = readBEInt(in);
  if (algorithmID != 0) {
    throw lucene::CorruptIndexException(
        "codec footer mismatch: unknown algorithmID: " + std::to_string(algorithmID));
  }
  // checksum capture must happen BEFORE reading the trailing 8-byte CRC field.
  int64_t actualChecksum = in.getChecksum();
  int64_t expectedChecksum = readBELong(in);
  if ((expectedChecksum & static_cast<int64_t>(0xFFFFFFFF00000000LL)) != 0) {
    throw lucene::CorruptIndexException(
        "Illegal CRC-32 checksum: " + std::to_string(expectedChecksum));
  }
  if (expectedChecksum != actualChecksum) {
    throw lucene::CorruptIndexException(
        "checksum failed: expected=" + std::to_string(expectedChecksum) +
        " actual=" + std::to_string(actualChecksum));
  }
  return actualChecksum;
}

int CodecUtil::checkHeaderNoMagic(lucene::store::DataInput& in, const std::string& codec,
                                   int minVersion, int maxVersion) {
  std::string actualCodec = in.readString();
  if (actualCodec != codec) {
    throw lucene::CorruptIndexException(
        "codec mismatch: actual codec=" + actualCodec + " vs expected codec=" + codec);
  }
  int actualVersion = readBEInt(in);
  if (actualVersion < minVersion) {
    throw lucene::IndexFormatTooOldException(
        "Format version is older than supported: " + std::to_string(actualVersion) +
        " (minimum=" + std::to_string(minVersion) + ", maximum=" + std::to_string(maxVersion) +
        ")");
  }
  if (actualVersion > maxVersion) {
    throw lucene::IndexFormatTooNewException(
        "Format version is newer than supported: " + std::to_string(actualVersion) +
        " (minimum=" + std::to_string(minVersion) + ", maximum=" + std::to_string(maxVersion) +
        ")");
  }
  return actualVersion;
}

void CodecUtil::checkIndexHeaderSuffix(lucene::store::DataInput& in,
                                        const std::string& expectedSuffix) {
  int suffixLen = static_cast<int>(in.readByte());
  std::string actualSuffix(suffixLen, '\0');
  if (suffixLen > 0) {
    in.readBytes(reinterpret_cast<uint8_t*>(&actualSuffix[0]), suffixLen);
  }
  if (actualSuffix != expectedSuffix) {
    throw lucene::CorruptIndexException(
        "file mismatch: expected suffix=" + expectedSuffix + " actual suffix=" + actualSuffix);
  }
}

int64_t CodecUtil::checkFooter(lucene::store::ChecksumIndexInput& in,
                                const std::exception_ptr& priorE) {
  if (!priorE) {
    return checkFooter(in);
  }

  // priorE is set: skip any unread bytes so we land exactly at the footer,
  // then do a best-effort footer validation (mirrors Java's behaviour).
  // If the footer check reveals corruption, re-throw that; otherwise re-throw priorE.
  int64_t remaining = in.length() - in.getFilePointer();
  int64_t expected = static_cast<int64_t>(footerLength());
  if (remaining < expected) {
    // We've already read into the footer due to the prior error — indeterminate.
    std::rethrow_exception(priorE);
  }
  try {
    in.skipBytes(static_cast<size_t>(remaining - expected));
    // Best-effort: if the footer is corrupt, that becomes the primary exception.
    try {
      checkFooter(in);
    } catch (...) {
      // Footer corrupt — re-throw the footer error (it's the real cause).
      throw;
    }
  } catch (lucene::CorruptIndexException&) {
    // Corruption detected: rethrow it (priorE becomes suppressed, but C++ has no
    // addSuppressed — we just surface the corruption exception).
    throw;
  } catch (...) {
    // Unexpected error during skip/read — swallow and fall through to rethrow priorE.
  }
  std::rethrow_exception(priorE);
}

// Big-endian helpers (MSB first) used exclusively by CodecUtil header/footer fields.
// All other DataInput/DataOutput methods use little-endian (Lucene 9 on-disk format).

int32_t CodecUtil::readBEInt(lucene::store::DataInput& in) {
  uint8_t b0 = in.readByte();
  uint8_t b1 = in.readByte();
  uint8_t b2 = in.readByte();
  uint8_t b3 = in.readByte();
  return (static_cast<int32_t>(b0) << 24) | (static_cast<int32_t>(b1) << 16) |
         (static_cast<int32_t>(b2) << 8) | static_cast<int32_t>(b3);
}

int64_t CodecUtil::readBELong(lucene::store::DataInput& in) {
  int64_t hi = static_cast<uint32_t>(readBEInt(in));
  int64_t lo = static_cast<uint32_t>(readBEInt(in));
  return (hi << 32) | lo;
}

void CodecUtil::writeBEInt(lucene::store::DataOutput& out, int32_t v) {
  out.writeByte(static_cast<uint8_t>((v >> 24) & 0xFF));
  out.writeByte(static_cast<uint8_t>((v >> 16) & 0xFF));
  out.writeByte(static_cast<uint8_t>((v >> 8) & 0xFF));
  out.writeByte(static_cast<uint8_t>(v & 0xFF));
}

void CodecUtil::writeBELong(lucene::store::DataOutput& out, int64_t v) {
  writeBEInt(out, static_cast<int32_t>(v >> 32));
  writeBEInt(out, static_cast<int32_t>(v & 0xFFFFFFFFLL));
}

int64_t CodecUtil::retrieveChecksum(lucene::store::IndexInput& in) {
  if (in.length() < FOOTER_LENGTH) {
    throw lucene::CorruptIndexException(
        "misplaced codec footer: length=" + std::to_string(in.length()));
  }
  in.seek(in.length() - FOOTER_LENGTH);
  int magic = readBEInt(in);
  if (magic != FOOTER_MAGIC) {
    throw lucene::CorruptIndexException(
        "codec footer mismatch: actual=" + std::to_string(magic) +
        " vs expected=" + std::to_string(FOOTER_MAGIC));
  }
  int algorithmID = readBEInt(in);
  if (algorithmID != 0) {
    throw lucene::CorruptIndexException(
        "codec footer mismatch: unknown algorithmID: " + std::to_string(algorithmID));
  }
  int64_t crc = readBELong(in);
  if ((crc & static_cast<int64_t>(0xFFFFFFFF00000000LL)) != 0) {
    throw lucene::CorruptIndexException("Illegal CRC-32 checksum: " + std::to_string(crc));
  }
  return crc;
}

int64_t CodecUtil::checksumEntireFile(lucene::store::IndexInput& in) {
  // Seek to beginning and wrap in a checksum reader.
  in.seek(0);
  // clone() the input so we get our own file pointer.
  auto cloned = std::dynamic_pointer_cast<lucene::store::IndexInput>(in.clone());
  if (!cloned) {
    throw lucene::IOException("checksumEntireFile: clone() did not return IndexInput");
  }
  auto checksumIn = std::make_shared<lucene::store::BufferedChecksumIndexInput>(cloned);

  // Read all bytes up to (but not including) the footer.
  int64_t fileLen = checksumIn->length();
  if (fileLen < FOOTER_LENGTH) {
    throw lucene::CorruptIndexException(
        "checksumEntireFile: file too short, length=" + std::to_string(fileLen));
  }
  int64_t contentLen = fileLen - FOOTER_LENGTH;

  constexpr size_t BUF = 4096;
  std::vector<uint8_t> buf(BUF);
  int64_t remaining = contentLen;
  while (remaining > 0) {
    size_t toRead = static_cast<size_t>(remaining < static_cast<int64_t>(BUF)
                                            ? remaining : static_cast<int64_t>(BUF));
    checksumIn->readBytes(buf.data(), toRead);
    remaining -= static_cast<int64_t>(toRead);
  }

  return checkFooter(*checksumIn);
}

}  // namespace lucene::codecs
