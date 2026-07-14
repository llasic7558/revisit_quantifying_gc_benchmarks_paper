// Proves zxing-cpp links and its read API compiles: a blank 4x4 grayscale
// image must decode to zero barcodes.
#include "ReadBarcode.h"
#include "ReaderOptions.h"
#include <cstdio>
#include <cstdint>

int main() {
    uint8_t blank[4 * 4] = {0};                 // all-black Lum plane
    ZXing::ImageView view(blank, 4, 4, ZXing::ImageFormat::Lum);
    ZXing::ReaderOptions opts;
    opts.setTryHarder(true).setFormats(ZXing::BarcodeFormat::Any);
    auto results = ZXing::ReadBarcodes(view, opts);
    if (!results.empty()) {
        std::fprintf(stderr, "FAIL: blank image produced %zu barcodes\n", results.size());
        return 1;
    }
    std::printf("cpp-zxing link OK (zxing-cpp read API resolved)\n");
    return 0;
}
