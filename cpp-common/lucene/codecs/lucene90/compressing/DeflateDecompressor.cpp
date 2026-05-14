// C++ port of org.apache.lucene.codecs.lucene90.DeflateWithPresetDictCompressionMode
// decompressor side only.
//
// Key implementation notes:
//   - Java uses Inflater(true) which means "nowrap" raw deflate (RFC 1951,
//     no zlib 2-byte header or 4-byte Adler-32 trailer).
//     In zlib this corresponds to inflateInit2(&zs, -15).
//   - Java's doDecompress() pads the input with one extra dummy byte (0x00)
//     to satisfy an old Java Inflater quirk.  We skip the padding since modern
//     zlib does not need it; inflate() with Z_SYNC_FLUSH/Z_FINISH handles the
//     end cleanly.
//   - Dictionary preset: after decompressing the dict block the caller resets
//     the inflater and calls setDictionary().  In raw-deflate mode zlib signals
//     Z_NEED_DICT after the first inflate() call when a preset dictionary was
//     used during compression.  We detect that and feed the dictionary.
//
// Phase 2 Task 22.

#include "DeflateDecompressor.hpp"

#include <cassert>
#include <cstring>
#include <stdexcept>
#include <string>

#include <zlib.h>

namespace lucene::codecs::lucene90::compressing {

// ---------------------------------------------------------------------------
// Internal helper — inflate one compressed segment from DataInput into buf,
// appending from buf.size() up to buf.size()+segment_size bytes.
//
// inflater_ptr is a z_stream* (type-erased to avoid exposing zlib in the
// header).  The z_stream must have been initialised with inflateInit2(…,-15)
// and reset (inflateReset) before this call.
// ---------------------------------------------------------------------------

static void inflate_segment(lucene::store::DataInput& in,
                             z_stream* zs,
                             const uint8_t* dict,
                             int dictLen,
                             std::vector<uint8_t>& scratch_compressed,
                             std::vector<uint8_t>& out_buf,
                             int expected_out_size) {
  // Read compressedLength (VInt).
  const int compressedLen = in.readVInt();
  if (compressedLen == 0) {
    // Empty segment — nothing to decompress.
    return;
  }

  // Grow scratch buffer and read compressed bytes.
  if (static_cast<int>(scratch_compressed.size()) < compressedLen + 1) {
    scratch_compressed.resize(static_cast<size_t>(compressedLen + 1));
  }
  in.readBytes(scratch_compressed.data(), static_cast<size_t>(compressedLen));
  // Java pads with a zero dummy byte; we keep compatibility.
  scratch_compressed[compressedLen] = 0;

  // For raw deflate (-15 windowBits), a preset dictionary must be fed to the
  // inflater BEFORE the first inflate() call — unlike the zlib-wrapped format
  // where Z_NEED_DICT is returned after the header and then the dictionary is
  // supplied.  Set it now if one is available.
  //
  // IMPORTANT: inflateSetDictionary is called BEFORE out_buf is resized.
  // The `dict` pointer often aliases out_buf.data() (for sub-blocks, the dict
  // is the already-decompressed prefix of the same buffer).  If we resize
  // out_buf first the vector may reallocate, invalidating the dict pointer.
  if (dict != nullptr && dictLen > 0) {
    int dret = inflateSetDictionary(zs, dict, static_cast<uInt>(dictLen));
    if (dret != Z_OK) {
      throw std::runtime_error(
          std::string("DeflateDecompressor: inflateSetDictionary failed: ") +
          (zs->msg ? zs->msg : ""));
    }
  }

  // Grow output buffer to accommodate new decompressed data.
  // Reserve first to avoid reallocation (which would invalidate any
  // dict pointer that aliases this buffer — already handled above, but
  // keeping the reserve avoids subtle future issues).
  out_buf.reserve(out_buf.size() + static_cast<size_t>(expected_out_size));
  const int outStart = static_cast<int>(out_buf.size());
  out_buf.resize(static_cast<size_t>(outStart + expected_out_size));

  zs->next_in  = scratch_compressed.data();
  zs->avail_in = static_cast<uInt>(compressedLen + 1);  // +1 dummy byte
  zs->next_out = out_buf.data() + outStart;
  zs->avail_out = static_cast<uInt>(expected_out_size);

  int ret = inflate(zs, Z_SYNC_FLUSH);

  if (ret != Z_OK && ret != Z_STREAM_END && ret != Z_BUF_ERROR) {
    const char* msg = (zs->msg != nullptr) ? zs->msg : "(no message)";
    throw std::runtime_error(
        std::string("DeflateDecompressor: inflate failed (") +
        std::to_string(ret) + "): " + msg);
  }

  // Trim output buffer to actual bytes written.
  const int written = expected_out_size - static_cast<int>(zs->avail_out);
  out_buf.resize(static_cast<size_t>(outStart + written));
}

// ---------------------------------------------------------------------------

void DeflateDecompressor::decompress(lucene::store::DataInput& in,
                                     int originalLength,
                                     int offset,
                                     int length,
                                     uint8_t* dest,
                                     int dOff) {
  assert(offset + length <= originalLength);

  if (length == 0) {
    return;
  }

  // Read header.
  const int dictLength  = in.readVInt();
  const int blockLength = in.readVInt();

  // Initialise raw-deflate inflater (nowrap = windowBits negative).
  z_stream zs{};
  int ret = inflateInit2(&zs, -15);
  if (ret != Z_OK) {
    throw std::runtime_error("DeflateDecompressor: inflateInit2 failed");
  }

  // uncompressed_ accumulates: [dict bytes | sub-block 0 | sub-block 1 | ...]
  uncompressed_.clear();

  try {
    // -----------------------------------------------------------------------
    // 1. Decompress the dictionary block.
    // -----------------------------------------------------------------------
    inflate_segment(in, &zs, /*dict=*/nullptr, /*dictLen=*/0,
                    compressed_, uncompressed_, dictLength);

    if (static_cast<int>(uncompressed_.size()) != dictLength) {
      throw std::runtime_error(
          "DeflateDecompressor: dict decompressed size mismatch: expected " +
          std::to_string(dictLength) + " got " +
          std::to_string(uncompressed_.size()));
    }

    // -----------------------------------------------------------------------
    // 2. Walk sub-blocks, skipping those before `offset`, reading those that
    //    overlap [offset, offset+length).
    //
    //    offsetInBlock tracks the position within the uncompressed original
    //    data (counting from 0, NOT including the dict).
    // -----------------------------------------------------------------------
    int offsetInBlock = dictLength;

    // Skip sub-blocks that end before `offset`.
    while (offsetInBlock + blockLength < offset) {
      const int compressedLen = in.readVInt();
      in.skipBytes(static_cast<size_t>(compressedLen));
      offsetInBlock += blockLength;
    }

    // Decompress sub-blocks that intersect [offset, offset+length).
    while (offsetInBlock < offset + length) {
      inflateReset(&zs);

      const uint8_t* dictPtr = uncompressed_.empty() ? nullptr : uncompressed_.data();
      inflate_segment(in, &zs, dictPtr, dictLength,
                      compressed_, uncompressed_, blockLength);
      offsetInBlock += blockLength;
    }

    // -----------------------------------------------------------------------
    // 3. Copy requested window [offset, offset+length) into dest[dOff..].
    //
    //    uncompressed_ layout: dict_bytes | sub-block bytes...
    //    The first decompressed byte of the original data starts at index 0
    //    (the dict is stored at [0..dictLength) and the sub-block bytes
    //    follow immediately).  `offset` is relative to the start of the
    //    original chunk (which starts at byte 0 of the uncompressed region,
    //    i.e. the same as the dict start).
    // -----------------------------------------------------------------------
    if (static_cast<int>(uncompressed_.size()) < offset + length) {
      throw std::runtime_error(
          "DeflateDecompressor: not enough uncompressed data: need " +
          std::to_string(offset + length) + " have " +
          std::to_string(uncompressed_.size()));
    }

    std::memcpy(dest + dOff, uncompressed_.data() + offset,
                static_cast<size_t>(length));
  } catch (...) {
    inflateEnd(&zs);
    throw;
  }

  inflateEnd(&zs);
}

}  // namespace lucene::codecs::lucene90::compressing
