#include "IndexFileNames.hpp"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace lucene::index {

const std::string IndexFileNames::SEGMENTS = "segments";
const std::string IndexFileNames::PENDING_SEGMENTS = "pending_segments";

namespace {

// long-to-string in base 36 (Java Character.MAX_RADIX), lowercase, matching
// Long.toString(gen, 36).
std::string toBase36(int64_t v) {
  if (v == 0) return "0";
  bool neg = v < 0;
  uint64_t u = neg ? static_cast<uint64_t>(-v) : static_cast<uint64_t>(v);
  std::string out;
  while (u > 0) {
    int d = static_cast<int>(u % 36);
    out.push_back(d < 10 ? static_cast<char>('0' + d) : static_cast<char>('a' + (d - 10)));
    u /= 36;
  }
  if (neg) out.push_back('-');
  std::reverse(out.begin(), out.end());
  return out;
}

int64_t fromBase36(const std::string& s) {
  int64_t result = 0;
  for (char c : s) {
    int d;
    if (c >= '0' && c <= '9') d = c - '0';
    else if (c >= 'a' && c <= 'z') d = c - 'a' + 10;
    else if (c >= 'A' && c <= 'Z') d = c - 'A' + 10;
    else return 0;
    result = result * 36 + d;
  }
  return result;
}

int indexOfSegmentName(const std::string& filename) {
  auto idx = filename.find('_', 1);
  if (idx == std::string::npos) {
    idx = filename.find('.');
  }
  return idx == std::string::npos ? -1 : static_cast<int>(idx);
}

}  // namespace

std::string IndexFileNames::fileNameFromGeneration(const std::string& base,
                                                    const std::string& ext, int64_t gen) {
  if (gen == -1) return "";
  if (gen == 0) return segmentFileName(base, "", ext);
  std::string out = base;
  out.push_back('_');
  out += toBase36(gen);
  if (!ext.empty()) {
    out.push_back('.');
    out += ext;
  }
  return out;
}

std::string IndexFileNames::segmentFileName(const std::string& segment,
                                             const std::string& suffix, const std::string& ext) {
  if (!ext.empty() || !suffix.empty()) {
    std::string out = segment;
    if (!suffix.empty()) {
      out.push_back('_');
      out += suffix;
    }
    if (!ext.empty()) {
      out.push_back('.');
      out += ext;
    }
    return out;
  }
  return segment;
}

bool IndexFileNames::matchesExtension(const std::string& filename, const std::string& ext) {
  std::string dotExt = "." + ext;
  if (filename.size() < dotExt.size()) return false;
  return std::equal(dotExt.rbegin(), dotExt.rend(), filename.rbegin());
}

std::string IndexFileNames::stripSegmentName(std::string filename) {
  int idx = indexOfSegmentName(filename);
  if (idx >= 0) filename = filename.substr(static_cast<size_t>(idx));
  return filename;
}

std::string IndexFileNames::parseSegmentName(std::string filename) {
  int idx = indexOfSegmentName(filename);
  if (idx >= 0) filename = filename.substr(0, static_cast<size_t>(idx));
  return filename;
}

std::string IndexFileNames::stripExtension(std::string filename) {
  auto idx = filename.find('.');
  if (idx != std::string::npos) filename = filename.substr(0, idx);
  return filename;
}

int64_t IndexFileNames::parseGeneration(const std::string& filename) {
  // assumes filename starts with "_". Cases:
  // segment.ext / segment_gen.ext / segment_codec_suffix.ext / segment_gen_codec_suffix.ext.
  std::string base = stripExtension(filename);
  if (base.empty() || base[0] != '_') return 0;
  std::string body = base.substr(1);
  std::vector<std::string> parts;
  std::string cur;
  for (char c : body) {
    if (c == '_') {
      parts.push_back(cur);
      cur.clear();
    } else {
      cur.push_back(c);
    }
  }
  parts.push_back(cur);
  if (parts.size() == 2 || parts.size() == 4) {
    return fromBase36(parts[1]);
  }
  return 0;
}

}  // namespace lucene::index
