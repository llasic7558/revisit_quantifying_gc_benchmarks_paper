#include "Decode.hpp"
#include <cstdio>

int main() {
    if (cpp_zxing::escape_tsv("a\tb\nc\rd") != "a\\tb\\nc\\rd") { std::puts("FAIL escape"); return 1; }

    if (cpp_zxing::format_row("dir/x.png", "QRCode", "he\tllo") !=
        "dir/x.png\tQRCode\the\\tllo") { std::puts("FAIL format_row"); return 1; }

    // Unreadable image -> LOAD_ERROR sentinel row.
    cpp_zxing::LoadedImage bad{};
    auto rows = cpp_zxing::decode_to_rows("dir/bad.png", bad, cpp_zxing::make_options());
    if (rows.size() != 1 || rows[0] != "dir/bad.png\tLOAD_ERROR\t") {
        std::printf("FAIL load_error: got %zu rows\n", rows.size());
        return 1;
    }
    std::puts("decode OK");
    return 0;
}
