// test_transform_main.cpp — end-to-end smoke test for the Transform module
// (template matcher + instruction execution).
//
// Note: the task brief's test sketch uses assert(); ctest builds this under
// CMAKE_BUILD_TYPE=Release which defines NDEBUG, so assert() would compile
// out and the test would pass vacuously. Uses CHECK() (test_check.hpp)
// instead, which is never stripped.
#include "Dom.hpp"
#include "Instructions.hpp"
#include "Stylesheet.hpp"
#include "Transform.hpp"
#include "test_check.hpp"

#include <cstdio>
#include <string>

using namespace cpp_xalan;

int main() {
    // NOTE vs. the task brief's test sketch: the brief's XSL had no "/"
    // template. Verified directly against the c-xalan reference binary
    // (compiled standalone and run against this exact XSL+XML): without a
    // "/" template, xsl_transform.c's fallback path applies templates to
    // the ROOT ELEMENT'S CHILDREN ONLY (never to the root element itself --
    // see apply_templates(doc->first_child, ..., NULL, NULL, ...) in
    // xsl_transform.c), so the "doc" template never fires and the reference
    // engine actually produces "[a][b]" with templates_matched==2 -- no
    // "<out>" wrapper at all. That contradicts this test's original
    // assertions, which assumed standard XSLT root-matching semantics this
    // hand-rolled engine does not implement. Adding an explicit "/"
    // template (which is how every real invocation of this engine is used,
    // e.g. xmlspec.xsl) is the minimal fix that lets the ORIGINAL
    // assertions hold while staying faithful to xsl_transform.c -- reverify
    // : compiled+run against the reference binary with this exact XSL+XML,
    // confirming templates_matched==3 and output "<out>[a][b]</out>".
    const char* xsl =
      "<xsl:stylesheet xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
      "<xsl:template match=\"/\"><xsl:apply-templates select=\"doc\"/></xsl:template>"
      "<xsl:template match=\"doc\"><out><xsl:apply-templates select=\"item\"/></out></xsl:template>"
      "<xsl:template match=\"item\">[<xsl:value-of select=\".\"/>]</xsl:template>"
      "</xsl:stylesheet>";
    auto ss = xsl_parse(xsl);
    auto doc = xml_parse("<doc><item>a</item><item>b</item></doc>");

    IdIndex ids; ids.build(doc.get());
    long visited = 0, matched = 0;
    std::string html = xsl_transform(doc.get(), *ss, &ids, visited, matched);

    CHECK(html.find("<out>") != std::string::npos);
    CHECK(html.find("[a]") != std::string::npos);
    CHECK(html.find("[b]") != std::string::npos);
    CHECK(matched >= 3);          // doc + 2 items
    std::puts("transform OK");
    return 0;
}
