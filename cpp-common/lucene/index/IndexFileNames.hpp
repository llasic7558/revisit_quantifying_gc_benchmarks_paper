#pragma once

#include <cstdint>
#include <string>

namespace lucene::index {

class IndexFileNames {
 public:
  static const std::string SEGMENTS;
  static const std::string PENDING_SEGMENTS;

  static std::string fileNameFromGeneration(const std::string& base, const std::string& ext,
                                             int64_t gen);
  static std::string segmentFileName(const std::string& segment, const std::string& suffix,
                                      const std::string& ext);
  static bool matchesExtension(const std::string& filename, const std::string& ext);
  static std::string stripSegmentName(std::string filename);
  static std::string parseSegmentName(std::string filename);
  static std::string stripExtension(std::string filename);
  static int64_t parseGeneration(const std::string& filename);
};

}  // namespace lucene::index
