// Xalan.cpp — faithful port of benchmarks/c-xalan/xalan.c's driver logic:
// corpus discovery (main's DIR/readdir loop + sort), fnv1a_hash, and the
// single-threaded rep/file transform loop (subset_transform_worker with
// num_threads == 1). See Xalan.hpp for what was deliberately dropped
// (pthread rep-split, libxslt engine backend).
#include "Xalan.hpp"

#include "Dom.hpp"
#include "Stylesheet.hpp"
#include "Transform.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace cpp_xalan {

namespace {

// Reads the whole file at `path` into a string. Mirrors c-xalan's
// read_file() (fopen/fseek/fread), minus the TRACKED_MALLOC bookkeeping
// (this port's allocation tracking is the T1 global new/delete interposer
// in cpp-common, not per-call tracked_malloc).
std::string read_file_or_throw(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        throw std::runtime_error("cannot read " + path);
    }
    std::ostringstream buf;
    buf << f.rdbuf();
    return buf.str();
}

// Ports c-xalan's fnv1a_hash(const char *data, size_t len).
uint32_t fnv1a_hash(const std::string& data) {
    uint32_t hash = 0x811c9dc5u;
    for (unsigned char c : data) {
        hash ^= c;
        hash *= 0x01000193u;
    }
    return hash;
}

// Strips a trailing ".xml" (exactly 4 chars) for the output filename.
// Mirrors c-xalan's `name[nlen - 4] = '\0';` truncation when it builds
// xml_names from the directory entry.
std::string strip_xml_ext(const std::string& name) {
    if (name.size() > 4 && name.compare(name.size() - 4, 4, ".xml") == 0) {
        return name.substr(0, name.size() - 4);
    }
    return name;
}

} // namespace

std::vector<std::string> discover_xml(const std::string& data_dir) {
    std::vector<std::string> files;
    for (const auto& entry : fs::directory_iterator(data_dir)) {
        std::string name = entry.path().filename().string();
        // Matches c-xalan: `nlen > 4 && strcmp(name+nlen-4, ".xml")==0 &&
        // strcmp(name, "index.xml")!=0` -- index.xml is a wrapper doc with
        // entity includes, skipped deliberately.
        if (name.size() > 4 && name.compare(name.size() - 4, 4, ".xml") == 0 &&
            name != "index.xml") {
            files.push_back(std::move(name));
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

LoadedWorkload load_workload(const std::string& data_dir) {
    LoadedWorkload w;

    // Parse the XSL stylesheet once (matches c-xalan's single xsl_parse()
    // call in main(), before the iteration loop).
    std::string xsl_text = read_file_or_throw(data_dir + "/xmlspec.xsl");
    w.stylesheet = xsl_parse(xsl_text);

    // Discover corpus + cache raw file contents (matches c-xalan's
    // xml_texts[] cache, populated once before the rep loop).
    w.names = discover_xml(data_dir);
    w.texts.reserve(w.names.size());
    for (const auto& name : w.names) {
        w.texts.push_back(read_file_or_throw(data_dir + "/" + name));
    }

    return w;
}

RunResult run_prepared(const LoadedWorkload& w, int reps, bool write_output,
                        const std::string& out_dir) {
    RunResult result;

    if (write_output && !out_dir.empty()) {
        std::error_code ec;
        fs::create_directories(out_dir, ec);
    }

    // Matches c-xalan's subset_transform_worker: `for rep in 0..num_reps:
    // for f in 0..num_files: xml_parse -> xsl_transform(doc, ss, NULL) ->
    // accumulate output_chars/checksum -> write on
    // (is_final_iter && rep==0) -> dom_free`. ids is always NULL/nullptr
    // here -- c-xalan never builds an IdIndex in this driver.
    for (int rep = 0; rep < reps; ++rep) {
        for (std::size_t f = 0; f < w.names.size(); ++f) {
            std::unique_ptr<Node> doc = xml_parse(w.texts[f]);
            std::string html = xsl_transform(doc.get(), *w.stylesheet, nullptr,
                                              result.nodes_visited,
                                              result.templates_matched);

            result.output_chars += static_cast<long>(html.size());
            result.checksum ^= fnv1a_hash(html);
            ++result.transforms;

            if (write_output && rep == 0 && !out_dir.empty()) {
                std::string out_path =
                    out_dir + "/" + strip_xml_ext(w.names[f]) + ".html";
                std::ofstream out(out_path, std::ios::binary);
                out << html;
            }
        }
    }

    return result;
}

RunResult run(const std::string& data_dir, int reps, bool write_output,
              const std::string& out_dir) {
    LoadedWorkload w = load_workload(data_dir);
    return run_prepared(w, reps, write_output, out_dir);
}

} // namespace cpp_xalan
