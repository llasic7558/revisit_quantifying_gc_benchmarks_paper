// Mirrors Apache Lucene 9.7.0
// org.apache.lucene.codecs.lucene90.blocktree.Stats
//
// Phase 2 Task 16.

#include "codecs/blocktree/Stats.hpp"

#include <iomanip>
#include <sstream>
#include <utility>

namespace lucene::codecs::blocktree {

Stats::Stats(std::string seg, std::string fld)
    : segment(std::move(seg)), field(std::move(fld)),
      blockCountByPrefixLen(10, 0) {}

std::string Stats::toString() const {
  std::ostringstream out;

  out << "  index FST:\n";
  out << "    " << indexNumBytes << " bytes\n";
  out << "  terms:\n";
  out << "    " << totalTermCount << " terms\n";

  out << "    " << totalTermBytes << " bytes";
  if (totalTermCount != 0) {
    std::ostringstream tmp;
    tmp << std::fixed << std::setprecision(1)
        << (static_cast<double>(totalTermBytes) /
            static_cast<double>(totalTermCount));
    out << " (" << tmp.str() << " bytes/term)";
  }
  out << "\n";

  out << "  blocks:\n";
  out << "    " << totalBlockCount << " blocks\n";
  out << "    " << termsOnlyBlockCount << " terms-only blocks\n";
  out << "    " << subBlocksOnlyBlockCount << " sub-block-only blocks\n";
  out << "    " << mixedBlockCount << " mixed blocks\n";
  out << "    " << floorBlockCount << " floor blocks\n";
  out << "    " << (totalBlockCount - floorSubBlockCount) << " non-floor blocks\n";
  out << "    " << floorSubBlockCount << " floor sub-blocks\n";

  // Uncompressed suffix bytes line.
  out << "    " << totalUncompressedBlockSuffixBytes
      << " term suffix bytes before compression";
  if (totalBlockCount != 0) {
    std::ostringstream tmp;
    tmp << std::fixed << std::setprecision(1)
        << (static_cast<double>(totalBlockSuffixBytes) /
            static_cast<double>(totalBlockCount));
    out << " (" << tmp.str() << " suffix-bytes/block)";
  }
  out << "\n";

  // Compressed suffix bytes line with compression ratio.
  // Build compression-algorithm counts string first.
  std::string compressionCounts;
  static const char* kAlgNames[3] = {"UNCOMPRESSED", "LOWERCASE_ASCII", "LZ4"};
  for (int code = 0; code < 3; ++code) {
    if (compressionAlgorithms[code] == 0) continue;
    if (!compressionCounts.empty()) compressionCounts += ", ";
    compressionCounts += kAlgNames[code];
    compressionCounts += ": ";
    compressionCounts += std::to_string(compressionAlgorithms[code]);
  }

  out << "    " << totalBlockSuffixBytes << " compressed term suffix bytes";
  if (totalBlockCount != 0) {
    double ratio = totalUncompressedBlockSuffixBytes > 0
                       ? (static_cast<double>(totalBlockSuffixBytes) /
                          static_cast<double>(totalUncompressedBlockSuffixBytes))
                       : 0.0;
    std::ostringstream tmp;
    tmp << std::fixed << std::setprecision(2) << ratio;
    out << " (" << tmp.str()
        << " compression ratio - compression count by algorithm: "
        << compressionCounts << ")";
  }
  out << "\n";

  // Stats bytes line.
  out << "    " << totalBlockStatsBytes << " term stats bytes";
  if (totalBlockCount != 0) {
    std::ostringstream tmp;
    tmp << std::fixed << std::setprecision(1)
        << (static_cast<double>(totalBlockStatsBytes) /
            static_cast<double>(totalBlockCount));
    out << "  (" << tmp.str() << " stats-bytes/block)";
  }
  out << "\n";

  // Other bytes line.
  out << "    " << totalBlockOtherBytes << " other bytes";
  if (totalBlockCount != 0) {
    std::ostringstream tmp;
    tmp << std::fixed << std::setprecision(1)
        << (static_cast<double>(totalBlockOtherBytes) /
            static_cast<double>(totalBlockCount));
    out << " (" << tmp.str() << " other-bytes/block)";
  }
  out << "\n";

  // Per-prefix-length histogram.
  if (totalBlockCount != 0) {
    out << "    by prefix length:\n";
    for (int prefix = 0;
         prefix < static_cast<int>(blockCountByPrefixLen.size()); ++prefix) {
      const int32_t blockCount = blockCountByPrefixLen[prefix];
      if (blockCount != 0) {
        std::ostringstream tmp;
        tmp << std::setw(2) << prefix;
        out << "      " << tmp.str() << ": " << blockCount << "\n";
      }
    }
  }

  return out.str();
}

}  // namespace lucene::codecs::blocktree
