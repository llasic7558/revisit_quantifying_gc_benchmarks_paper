// Xalan.hpp — driver: corpus discovery + the rep/file transform loop, for
// cpp-xalan.
//
// Idiomatic C++ port of c-xalan's xalan.c driver (main, corpus discovery,
// the single-threaded subset_transform_worker rep loop, fnv1a_hash).
// SINGLE-THREADED ONLY: c-xalan's pthread rep-split (ThreadCtx, -t N,
// transform_worker) and its libxslt engine backend are both dropped — see
// the task brief. `run()` always behaves like c-xalan's `-t 1` path.
#ifndef CPP_XALAN_XALAN_HPP
#define CPP_XALAN_XALAN_HPP

#include "Stylesheet.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace cpp_xalan {

// List the *.xml files directly under data_dir, EXCLUDING index.xml (it's a
// wrapper doc with entity includes — matches c-xalan's discovery loop),
// sorted by filename for a deterministic corpus order.
std::vector<std::string> discover_xml(const std::string& data_dir);

// Workload counters accumulated across the whole run() call. Mirrors
// c-xalan's wl_xml_nodes_visited / wl_templates_matched / wl_output_chars_
// written globals plus the per-run transform count and combined checksum
// (xalan.c's ThreadCtx::checksum, XOR-combined across threads there; here
// there is only ever one "thread" so it's a plain running XOR).
struct RunResult {
    long transforms = 0;
    long nodes_visited = 0;
    long templates_matched = 0;
    long output_chars = 0;
    uint32_t checksum = 0;
};

// The parsed stylesheet + discovered/pre-read corpus, loaded ONCE. Mirrors
// c-xalan's main(): the single xsl_parse() call and the xml_texts[]/
// xml_names[] cache populated before the num_iterations loop (see
// xalan.c's main(), roughly lines 281-355) -- neither is repeated per -n
// iteration.
struct LoadedWorkload {
    std::unique_ptr<Stylesheet> stylesheet;
    std::vector<std::string> names;
    std::vector<std::string> texts;
};

// Parses <data_dir>/xmlspec.xsl and reads every file from discover_xml
// (data_dir) into memory exactly once. Matches c-xalan's one-time load in
// main(), before its num_iterations loop.
LoadedWorkload load_workload(const std::string& data_dir);

// Runs the rep/file transform loop against an already-loaded workload: for
// each of `reps` repetitions, transform every corpus file (parsed fresh
// each rep, matching c-xalan's per-rep xml_parse/dom_free) -- no disk I/O
// beyond optional output writes. Passes ids = nullptr to xsl_transform,
// matching c-xalan's subset_transform_worker call `xsl_transform(doc,
// ctx->stylesheet, NULL)` (no DTD processing, so id() always resolves
// empty). If write_output is true, writes "<out_dir>/<name>.html" for
// every file on the FIRST repetition only (mirrors c-xalan's `rep == 0`
// guard in its write-output check; callers wanting "final iteration only"
// semantics decide that by only passing write_output=true on the last of
// several run_prepared() calls — see main.cpp). Matches xalan.c's
// num_iterations loop (roughly lines 362-423), which calls
// transform_worker() per iteration against the already-loaded workload.
RunResult run_prepared(const LoadedWorkload& w, int reps, bool write_output,
                        const std::string& out_dir);

// Convenience wrapper: load_workload(data_dir) then run_prepared(...) once.
// Kept for callers (and the smoke test) that want the stylesheet parse +
// corpus load and the transform loop in a single call; main.cpp instead
// calls load_workload() once and run_prepared() per -n iteration so the
// load isn't repeated -- see main.cpp's iteration loop.
RunResult run(const std::string& data_dir, int reps, bool write_output,
              const std::string& out_dir);

} // namespace cpp_xalan

#endif // CPP_XALAN_XALAN_HPP
