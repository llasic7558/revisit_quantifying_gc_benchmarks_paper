// test_stylesheet_main.cpp — smoke test for the Stylesheet module (XSL
// parser + instruction hierarchy). Uses CHECK (test_check.hpp), not
// assert(): ctest builds Release/NDEBUG, which strips assert() and would
// make this test vacuously pass.
#include "Instructions.hpp"
#include "Stylesheet.hpp"
#include "test_check.hpp"

#include <cstdio>

using namespace cpp_xalan;

int main() {
    const char* xsl =
        "<xsl:stylesheet xmlns:xsl=\"http://www.w3.org/1999/XSL/Transform\" version=\"1.0\">"
        "<xsl:template match=\"doc\"><html><xsl:apply-templates/></html></xsl:template>"
        "<xsl:template match=\"p\"><xsl:value-of select=\".\"/></xsl:template>"
        "</xsl:stylesheet>";
    auto ss = xsl_parse(xsl);
    CHECK(ss->templates.size() == 2);

    // name index resolves element 'p' to its template
    auto it = ss->name_index.find("p");
    CHECK(it != ss->name_index.end() && it->second.size() == 1);

    // 'doc' template body starts with a literal <html> element
    const XslTemplate& tdoc = ss->templates.at(0);
    CHECK(tdoc.match == "doc");
    CHECK(!tdoc.body.empty());
    CHECK(dynamic_cast<const LiteralElement*>(tdoc.body.at(0).get()) != nullptr);

    std::puts("stylesheet OK");
    return 0;
}
