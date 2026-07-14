#include "Decode.hpp"
#include "ReadBarcode.h"
#include <string>

namespace cpp_zxing {

std::string escape_tsv(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '\t': out += "\\t"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            default:   out += c;     break;
        }
    }
    return out;
}

std::string format_row(const std::string& path, const std::string& fmt,
                       const std::string& text) {
    return path + "\t" + fmt + "\t" + escape_tsv(text);
}

ZXing::ReaderOptions make_options() {
    ZXing::ReaderOptions opts;
    opts.setTryHarder(true)
        .setTryRotate(true)
        .setTryInvert(true)
        .setTryDownscale(true)
        .setFormats(ZXing::BarcodeFormat::Any);
    return opts;
}

std::vector<std::string> decode_to_rows(const std::string& path,
                                        const LoadedImage& img,
                                        const ZXing::ReaderOptions& opts) {
    std::vector<std::string> rows;
    if (!img.ok()) {
        rows.push_back(path + "\tLOAD_ERROR\t");
        return rows;
    }
    auto results = ZXing::ReadBarcodes(img.view(), opts);
    for (const auto& b : results) {
        if (!b.isValid()) continue;
        rows.push_back(format_row(path, ZXing::ToString(b.format()), b.text()));
    }
    if (rows.empty()) rows.push_back(path + "\tNOT_FOUND\t");
    return rows;
}

}  // namespace cpp_zxing
