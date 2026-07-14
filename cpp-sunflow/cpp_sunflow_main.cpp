#include "alloc_track.hpp"
#include "benchmark_scene.hpp"
#include "benchmark_validation.hpp"
#include "core/display/file_display.hpp"
#include "core/renderer/bucket_renderer.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

namespace {

struct SizePreset {
    const char* name;
    int resolution;
    int threshold;
};

constexpr SizePreset kPresets[] = {
    {"small", 32, 12},
    {"default", 1024, 30},
    {"large", 4096, 80},
};

const char* default_golden_name(const char* size_name) {
    if (std::strcmp(size_name, "small") == 0) {
        return "golden_0020.png";
    }
    if (std::strcmp(size_name, "default") == 0) {
        return "golden_0400.png";
    }
    if (std::strcmp(size_name, "large") == 0) {
        return "golden_1000.png";
    }
    return "";
}

const SizePreset* find_preset(const char* name) {
    for (const auto& preset : kPresets) {
        if (std::strcmp(name, preset.name) == 0) {
            return &preset;
        }
    }
    return nullptr;
}

struct GoldenLoad {
    org::sunflow::benchmark::ImageData image;
    std::string label;
};

void usage(const char* argv0) {
    std::fprintf(stderr,
                 "Usage: %s -s small|default|large [-n N] [-t N] "
                 "[--output path] [--golden path] [--alloc-stats] [--progress]\n",
                 argv0);
}

GoldenLoad load_golden(const char* explicit_path, const char* size_name) {
    if (explicit_path) {
        GoldenLoad load;
        load.image = org::sunflow::benchmark::load_png_argb(explicit_path);
        load.label = explicit_path;
        return load;
    }
    std::filesystem::path path = std::filesystem::path("resources") / default_golden_name(size_name);
    if (std::filesystem::exists(path)) {
        GoldenLoad load;
        load.image = org::sunflow::benchmark::load_png_argb(path.string());
        load.label = path.string();
        return load;
    }
    std::string entry = std::string("resources/") + default_golden_name(size_name);
    const char* jarCandidates[] = {
        "dacapo-23.11-MR2-chopin/jar/sunflow/sunflow-0.07.2.jar",
        "../dacapo-23.11-MR2-chopin/jar/sunflow/sunflow-0.07.2.jar",
        "benchmarks/dacapo-23.11-MR2-chopin/jar/sunflow/sunflow-0.07.2.jar",
    };
    for (const char* jar : jarCandidates) {
        if (!std::filesystem::exists(jar)) {
            continue;
        }
        GoldenLoad load;
        load.image = org::sunflow::benchmark::load_png_argb_from_zip_entry(jar, entry);
        load.label = std::string(jar) + ":" + entry;
        if (load.image.valid()) {
            return load;
        }
    }
    return GoldenLoad();
}

void ensure_parent_directory(const char* filename) {
    std::filesystem::path path(filename);
    std::filesystem::path parent = path.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent);
    }
}

}  // namespace

int main(int argc, char** argv) {
    const SizePreset* size = nullptr;
    const char* output = "scratch/out.png";
    const char* golden = nullptr;
    int iterations = 1;
    int threads = 1;
    bool alloc_stats = false;
    bool progress = false;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "-s") == 0 && i + 1 < argc) {
            size = find_preset(argv[++i]);
            if (!size) {
                std::fprintf(stderr, "bad size: %s\n", argv[i]);
                usage(argv[0]);
                return 2;
            }
        } else if (std::strcmp(argv[i], "-n") == 0 && i + 1 < argc) {
            iterations = std::atoi(argv[++i]);
            if (iterations < 1) iterations = 1;
        } else if (std::strcmp(argv[i], "-t") == 0 && i + 1 < argc) {
            threads = std::atoi(argv[++i]);
            if (threads < 1) threads = 1;
        } else if (std::strcmp(argv[i], "--output") == 0 && i + 1 < argc) {
            output = argv[++i];
        } else if (std::strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            output = argv[++i];
        } else if (std::strcmp(argv[i], "--golden") == 0 && i + 1 < argc) {
            golden = argv[++i];
        } else if (std::strcmp(argv[i], "--alloc-stats") == 0) {
            alloc_stats = true;
        } else if (std::strcmp(argv[i], "--progress") == 0) {
            progress = true;
        } else if (std::strcmp(argv[i], "-h") == 0 ||
                   std::strcmp(argv[i], "--help") == 0) {
            usage(argv[0]);
            return 1;
        } else {
            std::fprintf(stderr, "unknown arg: %s\n", argv[i]);
            usage(argv[0]);
            return 2;
        }
    }

    if (!size) {
        usage(argv[0]);
        return 2;
    }

    track_allocs = alloc_stats ? 1 : 0;
    bool progress_enabled = progress || std::strcmp(size->name, "default") == 0;

    std::fprintf(stderr,
                 "cpp_sunflow DaCapo Sunflow renderer\n"
                 "  size        : %s\n"
                 "  resolution  : %dx%d\n"
                 "  threshold   : %d\n"
                 "  iterations  : %d\n"
                 "  threads     : %d\n"
                 "  progress    : %s\n"
                 "  output      : %s\n"
                 "  golden      : %s\n",
                 size->name,
                 size->resolution,
                 size->resolution,
                 size->threshold,
                 iterations,
                 threads,
                 progress_enabled ? "on" : "off",
                 output,
                 golden ? golden : "(resources directory)");

    auto renderScene = org::sunflow::benchmark::buildBenchmarkRenderScene(size->resolution, threads);
    renderScene.description.options.addBoolean("bench.progress", progress_enabled);
    const auto& scene = renderScene.description;
    std::fprintf(stderr,
                 "  scene       : %zu geometries, %zu shaders, %zu instances, %zu lights\n"
                 "  camera      : %s/%s\n",
                 scene.geometries.size(),
                 scene.shaders.size(),
                 scene.instances.size(),
                 scene.lights.size(),
                 scene.camera.name.c_str(),
                 scene.camera.lensType.c_str());

    ensure_parent_directory(output);
    bool rendered = false;
    bool saved = false;
    const org::sunflow::image::Bitmap* bitmap = nullptr;
    org::sunflow::core::display::FileDisplay display{std::string(output)};
    for (int iteration = 0; iteration < iterations; ++iteration) {
        org::sunflow::core::renderer::BucketRenderer renderer;
        auto render_start = std::chrono::steady_clock::now();
        renderScene.scene.render(renderScene.description.options, &renderer, &display);
        auto render_end = std::chrono::steady_clock::now();
        double render_seconds = std::chrono::duration<double>(render_end - render_start).count();
        std::fprintf(stderr,
                     "render: iteration=%d/%d elapsed=%.3fs\n",
                     iteration + 1,
                     iterations,
                     render_seconds);
        rendered = display.bitmap() != nullptr;
        saved = display.saved();
        bitmap = display.bitmap();
    }

    if (!rendered || !bitmap || !saved) {
        std::fprintf(stderr, "error: render did not produce a saved image at %s\n", output);
        if (alloc_stats) {
            print_alloc_stats(stderr);
        }
        return 1;
    }

    bool validationPassed = false;
    GoldenLoad goldenLoad = load_golden(golden, size->name);
    if (!goldenLoad.label.empty()) {
        auto& goldenImage = goldenLoad.image;
        if (!goldenImage.valid()) {
            std::fprintf(stderr, "validation: unable to load golden %s\n", goldenLoad.label.c_str());
        } else if (goldenImage.width != bitmap->getWidth() ||
                   goldenImage.height != bitmap->getHeight()) {
            std::fprintf(stderr,
                         "validation: dimension mismatch output=%dx%d golden=%dx%d\n",
                         bitmap->getWidth(), bitmap->getHeight(),
                         goldenImage.width, goldenImage.height);
        } else {
            auto reference = org::sunflow::benchmark::flip_rows_argb(
                goldenImage.argb, goldenImage.width, goldenImage.height);
            auto result = org::sunflow::benchmark::validate_rgb(
                bitmap->argbPixels(), reference, size->threshold,
                bitmap->getWidth(), bitmap->getHeight());
            validationPassed = result.passed;
            std::fprintf(stderr,
                         "validation: golden=%s diff=%lld threshold=%d %s\n",
                         goldenLoad.label.c_str(),
                         result.diff,
                         size->threshold,
                         result.passed ? "PASS" : "FAIL");
            if (!result.passed && result.diff >= 0) {
                std::fprintf(stderr,
                             "validation-summary: differing_pixels=%d max_pixel_diff=%d at=(%d,%d)\n",
                             result.differing_pixels,
                             result.max_pixel_diff,
                             result.max_pixel_x,
                             result.max_pixel_y);
                std::fprintf(stderr,
                             "validation-summary: diff_bounds=(%d,%d)-(%d,%d) "
                             "regions{tl=%lld/%d tr=%lld/%d bl=%lld/%d br=%lld/%d} "
                             "signed_rgb=(%lld,%lld,%lld)\n",
                             result.min_diff_x,
                             result.min_diff_y,
                             result.max_diff_x,
                             result.max_diff_y,
                             result.region_diff[0],
                             result.region_differing_pixels[0],
                             result.region_diff[1],
                             result.region_differing_pixels[1],
                             result.region_diff[2],
                             result.region_differing_pixels[2],
                             result.region_diff[3],
                             result.region_differing_pixels[3],
                             result.signed_red_diff,
                             result.signed_green_diff,
                             result.signed_blue_diff);
                std::fprintf(stderr, "validation-summary: hotspots=");
                bool printed = false;
                for (const auto& hotspot : result.largest_pixel_deltas) {
                    if (hotspot.diff <= 0) {
                        continue;
                    }
                    std::fprintf(stderr,
                                 "%s(%d,%d):%d[%06x/%06x]",
                                 printed ? ", " : "",
                                 hotspot.x,
                                 hotspot.y,
                                 hotspot.diff,
                                 hotspot.validation_rgb,
                                 hotspot.reference_rgb);
                    printed = true;
                }
                if (!printed) {
                    std::fprintf(stderr, "none");
                }
                std::fprintf(stderr, "\n");
            }
        }
    } else {
        std::fprintf(stderr,
                     "validation: skipped; expected resources/%s or pass --golden\n",
                     default_golden_name(size->name));
    }

    if (alloc_stats) {
        print_alloc_stats(stderr);
    }

    if (renderScene.complete && validationPassed) {
        return 0;
    }

    std::fprintf(stderr,
                 "\nerror: benchmark promotion gate remains closed: %s.\n"
                 "This target intentionally does not run the synthetic allocation "
                 "probe; use cpp_sunflow_alloc_probe for that experiment.\n",
                 renderScene.status.c_str());
    return 78;
}
