#ifndef CPP_ZXING_CORPUS_HPP
#define CPP_ZXING_CORPUS_HPP
#include <string>
#include <vector>
namespace cpp_zxing {
// Recursively enumerate image files under `root`, sorted lexicographically by
// full path, filtered to .jpg/.jpeg/.png/.gif/.bmp (case-insensitive).
std::vector<std::string> enumerate_images(const std::string& root);
}  // namespace cpp_zxing
#endif
