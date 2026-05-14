#pragma once

#include <array>
#include <cstdint>
#include <exception>
#include <string>

namespace lucene::store {
class IndexInput;
class IndexOutput;
class DataInput;
class DataOutput;
class ChecksumIndexInput;
}  // namespace lucene::store

namespace lucene::codecs {

class CodecUtil {
 public:
  static constexpr int CODEC_MAGIC = 0x3FD76C17;
  static constexpr int FOOTER_MAGIC = ~CODEC_MAGIC;
  static constexpr int FOOTER_LENGTH = 16;
  static constexpr int ID_LENGTH = 16;  // matches StringHelper.ID_LENGTH

  static int headerLength(const std::string& codec);
  static int indexHeaderLength(const std::string& codec, const std::string& suffix);
  static int64_t footerLength() { return FOOTER_LENGTH; }

  static void writeHeader(lucene::store::DataOutput& out, const std::string& codec, int version);
  static void writeIndexHeader(lucene::store::DataOutput& out, const std::string& codec,
                                int version, const uint8_t* id16, const std::string& suffix);
  static void writeFooter(lucene::store::IndexOutput& out);

  static int checkHeader(lucene::store::DataInput& in, const std::string& codec, int minVersion,
                          int maxVersion);
  // Like checkHeader but does NOT read the leading magic int (caller already did).
  static int checkHeaderNoMagic(lucene::store::DataInput& in, const std::string& codec,
                                 int minVersion, int maxVersion);
  static int checkIndexHeader(lucene::store::DataInput& in, const std::string& codec,
                               int minVersion, int maxVersion, const uint8_t* expectedID16,
                               const std::string& expectedSuffix);
  // Reads and validates the index-header suffix (called after ID bytes are consumed).
  static void checkIndexHeaderSuffix(lucene::store::DataInput& in, const std::string& expectedSuffix);
  static int64_t checkFooter(lucene::store::ChecksumIndexInput& in);
  // checkFooter with a prior exception: re-throws priorE if non-null after validating footer.
  static int64_t checkFooter(lucene::store::ChecksumIndexInput& in,
                              const std::exception_ptr& priorE);
  static int64_t retrieveChecksum(lucene::store::IndexInput& in);

  /**
   * Verifies checksum of an entire IndexInput (seek to 0, read all bytes,
   * validate footer).  Mirrors Java CodecUtil.checksumEntireFile().
   */
  static int64_t checksumEntireFile(lucene::store::IndexInput& in);

  // Big-endian helpers matching Java's CodecUtil.readBEInt/readBELong/writeBEInt/writeBELong.
  // "BE" in Lucene means the standard DataInput.readInt/readLong (big-endian), so these
  // are just aliases / wrappers for readInt/readLong.
  static int32_t readBEInt(lucene::store::DataInput& in);
  static int64_t readBELong(lucene::store::DataInput& in);
  static void writeBEInt(lucene::store::DataOutput& out, int32_t v);
  static void writeBELong(lucene::store::DataOutput& out, int64_t v);
};

}  // namespace lucene::codecs
