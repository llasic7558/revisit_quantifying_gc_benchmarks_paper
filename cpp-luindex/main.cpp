#include "Luindex.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>
#include <utility>

static void usage(const char* prog) {
  std::fprintf(stderr,
      "Usage: %s (-s <size> | --linedoc <files>...) [--output <dir>] [-n <N>] [--help]\n"
      "\n"
      "Options:\n"
      "  -s <size>             DaCapo preset (mirrors c-luindex semantics):\n"
      "                          small   = data/enwiki-anarchism-abydos.md\n"
      "                          default = small + enwiki-abydos-copleston.md\n"
      "                          large   = enwiki-1.txt + enwiki-2.txt\n"
      "                        Resolves files relative to ../dacapo-23.11-MR2-chopin/dat/luindex/\n"
      "                        if the file isn't found in cwd.\n"
      "  --linedoc <files>...  Explicit list of input line-doc files\n"
      "  --output <dir>        Output index directory (default: index-<size> or 'index')\n"
      "  -n <N>                Number of iterations to run (default: 1;\n"
      "                        DaCapo-style: iteration 0..N-2 act as warmup,\n"
      "                        last iteration is the measured one. Output dir\n"
      "                        is wiped between iterations to preserve\n"
      "                        OpenMode::CREATE semantics.)\n"
      "  --help, -h            Show this help message\n",
      prog);
}

// Resolve a relative input path: try as-is first, then under
// ../dacapo-23.11-MR2-chopin/dat/luindex/, then under cwd's
// dacapo subdir. Returns the first existing path or the bare
// filename (which will fail downstream with a clear error).
static std::string resolve_input(const std::string& fname) {
  std::vector<std::string> candidates = {
      fname,
      "../dacapo-23.11-MR2-chopin/dat/luindex/" + fname,
      "dacapo-23.11-MR2-chopin/dat/luindex/" + fname,
  };
  for (const auto& c : candidates) {
    std::error_code ec;
    if (std::filesystem::exists(c, ec)) return c;
  }
  return fname;
}

// DaCapo preset → input file list. Mirrors c-luindex/luindex.c so perf-harness
// rows for c-luindex and cpp-luindex describe the same workload at each size.
static bool resolve_preset(const std::string& size,
                           std::vector<std::string>& inputFiles) {
  if (size == "small") {
    inputFiles.push_back(resolve_input("enwiki-anarchism-abydos.md"));
  } else if (size == "default") {
    inputFiles.push_back(resolve_input("enwiki-anarchism-abydos.md"));
    inputFiles.push_back(resolve_input("enwiki-abydos-copleston.md"));
  } else if (size == "large") {
    inputFiles.push_back(resolve_input("enwiki-1.txt"));
    inputFiles.push_back(resolve_input("enwiki-2.txt"));
  } else {
    std::fprintf(stderr,
        "ERROR: unknown size '%s' (use small, default, large)\n", size.c_str());
    return false;
  }
  return true;
}

int main(int argc, char** argv) {
  std::vector<std::string> inputFiles;
  std::string outputDir;
  std::string sizeName;
  int32_t iterations = 1;

  // Parse command-line arguments
  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];

    if (arg == "-h" || arg == "--help") {
      usage(argv[0]);
      return 0;
    } else if (arg == "-s") {
      if (++i >= argc) {
        std::fprintf(stderr, "ERROR: -s requires a size (small, default, large)\n");
        return 1;
      }
      sizeName = argv[i];
    } else if (arg == "--linedoc") {
      // Collect all following arguments until we hit another flag
      ++i;
      while (i < argc && argv[i][0] != '-') {
        inputFiles.emplace_back(argv[i]);
        ++i;
      }
      --i;  // Back up one since the for loop will increment
    } else if (arg == "--output") {
      if (++i >= argc) {
        std::fprintf(stderr, "ERROR: --output requires a directory path\n");
        return 1;
      }
      outputDir = argv[i];
    } else if (arg == "-n") {
      if (++i >= argc) {
        std::fprintf(stderr, "ERROR: -n requires a number\n");
        return 1;
      }
      iterations = std::atoi(argv[i]);
      if (iterations < 1) {
        std::fprintf(stderr, "ERROR: -n must be >= 1\n");
        return 1;
      }
    } else {
      std::fprintf(stderr, "ERROR: unknown argument '%s'\n", arg.c_str());
      usage(argv[0]);
      return 1;
    }
  }

  // Resolve preset → input files (mirrors c-luindex semantics).
  if (!sizeName.empty()) {
    if (!inputFiles.empty()) {
      std::fprintf(stderr, "ERROR: -s and --linedoc are mutually exclusive\n");
      return 1;
    }
    if (!resolve_preset(sizeName, inputFiles)) return 1;
  }

  // Default output dir: index-<size> if -s was given, else 'index'
  if (outputDir.empty()) {
    outputDir = sizeName.empty() ? "index" : ("index-" + sizeName);
  }

  // Validate inputs
  if (inputFiles.empty()) {
    std::fprintf(stderr, "ERROR: no input files (use -s <size> or --linedoc)\n");
    usage(argv[0]);
    return 1;
  }

  try {
    // Run Luindex
    cppluindex::LuindexOptions opts;
    opts.inputFiles = std::move(inputFiles);
    opts.outputDir = outputDir;
    // Tell runLuindex to do exactly one pass; we drive iteration here so the
    // output directory can be wiped between iterations (preserving the
    // OpenMode::CREATE semantic) and so callers can implement DaCapo-style
    // warmup.
    opts.iterations = 1;

    int64_t finalCount = 0;
    for (int it = 0; it < iterations; ++it) {
      // Wipe the output dir so OpenMode::CREATE has clean state per iteration.
      std::error_code ec;
      std::filesystem::remove_all(opts.outputDir, ec);
      std::filesystem::create_directories(opts.outputDir, ec);
      finalCount = cppluindex::runLuindex(opts);
    }
    std::printf("Indexed %lld documents to %s (over %d iteration(s))\n",
                static_cast<long long>(finalCount), opts.outputDir.c_str(),
                iterations);
    return 0;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "ERROR: %s\n", e.what());
    return 1;
  }
}
