// test_serialize_main.cpp — smoke test for cpp-xalan's Serialize module.
//
// NOTE: uses CHECK() (test_check.hpp), not assert(). ctest builds run under
// CMAKE_BUILD_TYPE=Release, which defines NDEBUG and compiles out
// <cassert> assert() — that would make this test vacuously pass.
#include "Dom.hpp"
#include "Serialize.hpp"
#include "test_check.hpp"

#include <cstdio>

using namespace cpp_xalan;

int main() {
    auto doc = xml_parse("<p class=\"a\">x &lt; y</p>");
    std::string html = xml_serialize(doc->children.at(0).get());
    // element with attr, text with '<' re-escaped per serializer rules
    CHECK(html.find("<p") != std::string::npos);
    CHECK(html.find("class=\"a\"") != std::string::npos);
    CHECK(html.find("x &lt; y") != std::string::npos);

    // Void element: no closing tag, no children, even if constructed with attrs.
    {
        auto d = xml_parse("<div><br/><img src=\"x.png\"/></div>");
        std::string out = xml_serialize(d->children.at(0).get());
        CHECK(out.find("<br>") != std::string::npos);
        CHECK(out.find("</br>") == std::string::npos);
        CHECK(out.find("<img src=\"x.png\">") != std::string::npos);
        CHECK(out.find("</img>") == std::string::npos);
    }

    // Non-void element with no children: explicit close tag, not self-closed.
    {
        auto d = xml_parse("<div><span></span></div>");
        std::string out = xml_serialize(d->children.at(0).get());
        CHECK(out.find("<span></span>") != std::string::npos);
    }

    // Attribute value escaping: & < " must be escaped (not >).
    {
        auto d = xml_parse("<div id=\"x\"><a title=\"q\">t</a></div>");
        Node* a = d->children.at(0)->children.at(0).get();
        a->attrs.at(0).value = "5 & 6 < 7 \" done";
        std::string out = xml_serialize(a);
        CHECK(out.find("title=\"5 &amp; 6 &lt; 7 &quot; done\"") != std::string::npos);
    }

    // Attribute declaration order is preserved on output.
    {
        auto d = xml_parse("<div><x/></div>");
        Node* x = d->children.at(0)->children.at(0).get();
        x->add_attr("z", "1");
        x->add_attr("a", "2");
        x->add_attr("m", "3");
        std::string out = xml_serialize(x);
        std::size_t pz = out.find("z=\"1\"");
        std::size_t pa = out.find("a=\"2\"");
        std::size_t pm = out.find("m=\"3\"");
        CHECK(pz != std::string::npos && pa != std::string::npos && pm != std::string::npos);
        CHECK(pz < pa);
        CHECK(pa < pm);
    }

    // disable-output-escaping raw text node ("#raw"): output verbatim, no
    // entity encoding.
    {
        Node raw(NodeType::Text, "#raw", "<b>&raw&</b>");
        std::string out = xml_serialize(&raw);
        CHECK(out == "<b>&raw&</b>");
    }

    // Latin-1 text content becomes an HTML named entity (e.g. U+00E9 'e
    // acute' -> &eacute;), matching Xalan-J HTML output.
    {
        Node text_node(NodeType::Text, "", "caf\xC3\xA9");
        std::string out = xml_serialize(&text_node);
        CHECK(out == "caf&eacute;");
    }

    std::puts("serialize OK");
    return 0;
}
