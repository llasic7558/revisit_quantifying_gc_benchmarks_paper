#include "Corpus.hpp"
#include <algorithm>
#include <cctype>
#include <filesystem>
namespace fs = std::filesystem;

namespace cpp_zxing {

static bool is_image(const fs::path& p) {
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext == ".jpg" || ext == ".jpeg" || ext == ".png" ||
           ext == ".gif" || ext == ".bmp";
}

std::vector<std::string> enumerate_images(const std::string& root) {
    std::vector<std::string> out;
    for (const auto& entry : fs::recursive_directory_iterator(root)) {
        if (entry.is_regular_file() && is_image(entry.path()))
            out.push_back(entry.path().string());
    }
    std::sort(out.begin(), out.end());
    return out;
}

}  // namespace cpp_zxing
