// test_smoke_main.cpp — exercises run() plumbing via a temp data dir.
// Uses CHECK (test_check.hpp), NOT assert(): ctest builds under
// CMAKE_BUILD_TYPE=Release, which defines NDEBUG and strips assert().
#include "Xalan.hpp"
#include "test_check.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using namespace cpp_xalan;

int main() {
    fs::path d = fs::temp_directory_path() / "cpp_xalan_smoke";
    fs::create_directories(d);
    // NOTE vs. the task brief's sketch: the brief's XSL had no "/" template.
    // Without one, xsl_transform's fallback (see Transform.cpp / c-xalan's
    // xsl_transform.c) applies templates to the ROOT ELEMENT'S CHILDREN
    // ONLY -- never to the root element itself -- so a template matching
    // "doc" would never fire and templates_matched would stay 0,
    // contradicting the brief's own `templates_matched >= 2` assertion.
    // Task 6's test_transform_main.cpp hit and documented this exact issue;
    // same fix here: add an explicit "/" template that apply-templates
    // select="doc", so "doc" actually gets matched (this is also how every
    // real invocation of this engine works, e.g. xmlspec.xsl has a "/"
    // template). Keeps the brief's original assertions intact.
    { std::ofstream(d/"xmlspec.xsl") <<
        "<xsl:stylesheet xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"/\"><xsl:apply-templates select=\"doc\"/></xsl:template>"
        "<xsl:template match=\"doc\"><out><xsl:value-of select=\"item\"/></out></xsl:template>"
        "</xsl:stylesheet>"; }
    { std::ofstream(d / "a.xml") << "<doc><item>hello</item></doc>"; }
    { std::ofstream(d / "index.xml") << "<doc><item>SKIP</item></doc>"; }

    auto files = discover_xml(d.string());
    CHECK(files.size() == 1);                 // index.xml skipped

    RunResult r = run(d.string(), /*reps=*/2, /*write_output=*/false, "");
    CHECK(r.transforms == 2);                 // 1 file x 2 reps
    CHECK(r.templates_matched >= 2);
    CHECK(r.output_chars > 0);

    std::puts("smoke OK");
    return 0;
}
