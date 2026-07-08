// cpp-graphchi — DaCapo graphchi ALS port (idiomatic C++). Stub main;
// orchestration is wired in Task 9.
#include <cstdio>
#include <cstring>

namespace {
void usage(const char* argv0) {
    std::fprintf(stderr,
        "Usage: %s [-s small|default] [-t 1] [-n N] [--seed N] "
        "[--alloc-stats] [--dump-rmse FILE] [--write-factors PFX] "
        "[--dataset PATH] [--nshards N]\n", argv0);
}
}  // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "-h") || !std::strcmp(argv[i], "--help")) {
            usage(argv[0]);
            return 0;
        }
    }
    std::fprintf(stderr, "cpp-graphchi: not yet implemented (Task 9)\n");
    return 0;
}
