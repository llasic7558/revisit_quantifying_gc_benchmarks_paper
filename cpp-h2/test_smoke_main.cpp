#include "H2.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
namespace fs = std::filesystem;
using namespace cpp_h2;

int main() {
    fs::path tmp = fs::temp_directory_path() / "cpp_h2_smoke";
    fs::remove_all(tmp); fs::create_directories(tmp);
    RunConfig cfg;
    cfg.display_name = "smoke"; cfg.warehouses = 2; cfg.transactions = 400;
    cfg.output_dir = (tmp / "out").string();
    cfg.state_stats_path = (tmp / "state.json").string();
    int rc = run(cfg);
    if (rc != 0) { std::fprintf(stderr, "run rc=%d\n", rc); return 1; }
    std::ifstream out((tmp / "out" / "h2.out0"));
    if (!out) { std::fprintf(stderr, "no h2.out0\n"); return 1; }
    int lines = 0; std::string s; while (std::getline(out, s)) ++lines;
    if (lines != 401) { std::fprintf(stderr, "want 401 lines (header+400), got %d\n", lines); return 1; }
    if (!fs::exists(tmp / "state.json")) { std::fprintf(stderr, "no state.json\n"); return 1; }
    std::printf("SMOKE TEST PASSED\n");
    return 0;
}
