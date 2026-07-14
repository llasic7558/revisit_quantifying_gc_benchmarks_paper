#ifndef CPP_ZXING_DECODE_HPP
#define CPP_ZXING_DECODE_HPP
#include "ImageLoad.hpp"
#include "ReaderOptions.h"
#include <string>
#include <vector>

namespace cpp_zxing {

std::string escape_tsv(const std::string& s);
std::string format_row(const std::string& path, const std::string& fmt,
                       const std::string& text);
ZXing::ReaderOptions make_options();

// One TSV row per detected barcode (multi). NOT_FOUND if none decode;
// LOAD_ERROR if the image failed to load.
std::vector<std::string> decode_to_rows(const std::string& path,
                                        const LoadedImage& img,
                                        const ZXing::ReaderOptions& opts);

}  // namespace cpp_zxing
#endif
