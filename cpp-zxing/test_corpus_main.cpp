#include "Corpus.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
namespace fs = std::filesystem;

static void touch(const fs::path& p) { std::ofstream(p) << "x"; }

int main() {
    fs::path tmp = fs::temp_directory_path() / "cpp_zxing_corpus_test";
    fs::remove_all(tmp);
    fs::create_directories(tmp / "sub");
    touch(tmp / "b.png");
    touch(tmp / "a.JPG");            // uppercase ext must be accepted
    touch(tmp / "note.txt");         // non-image must be filtered out
    touch(tmp / "sub" / "c.gif");    // recursive

    auto imgs = cpp_zxing::enumerate_images(tmp.string());
    fs::remove_all(tmp);

    if (imgs.size() != 3) { std::fprintf(stderr, "FAIL: got %zu, want 3\n", imgs.size()); return 1; }
    // Lexicographic sort of full paths: a.JPG < b.png < sub/c.gif
    if (imgs[0].find("a.JPG") == std::string::npos ||
        imgs[1].find("b.png") == std::string::npos ||
        imgs[2].find("c.gif") == std::string::npos) {
        std::fprintf(stderr, "FAIL: wrong order: %s %s %s\n",
                     imgs[0].c_str(), imgs[1].c_str(), imgs[2].c_str());
        return 1;
    }
    std::printf("corpus OK\n");
    return 0;
}
