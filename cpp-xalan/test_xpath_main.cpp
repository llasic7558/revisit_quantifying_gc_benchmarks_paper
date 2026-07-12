// test_xpath_main.cpp — focused coverage for cpp-xalan's XPath evaluator.
//
// Note: the task brief's test sketch uses assert(); ctest builds this under
// CMAKE_BUILD_TYPE=Release which defines NDEBUG, so assert() would compile
// out and the test would pass vacuously. Uses CHECK() (test_check.hpp)
// instead, which is never stripped.
#include "Dom.hpp"
#include "XPath.hpp"
#include "test_check.hpp"

#include <cstdio>

using namespace cpp_xalan;

int main() {
    auto doc = xml_parse(
        "<book><chapter id=\"c1\"><title>T1</title><p>a</p><p>b</p></chapter>"
        "<chapter id=\"c2\"><title>T2</title></chapter></book>");
    Node* book = doc->children.at(0).get();

    IdIndex ids;
    ids.build(doc.get());
    CHECK(ids.lookup("c1") != nullptr);
    CHECK(ids.lookup("c1")->name == "chapter");
    CHECK(ids.lookup("nope") == nullptr);

    XPathContext ctx;
    ctx.context_node = book;
    ctx.ids = &ids;

    NodeSet chapters = xpath_eval_nodeset("chapter", ctx);
    CHECK(chapters.size() == 2);

    NodeSet ps = xpath_eval_nodeset("chapter/p", ctx);
    CHECK(ps.size() == 2);

    // string-value of first title
    XPathContext c1;
    c1.context_node = chapters.at(0);
    c1.ids = &ids;
    CHECK(xpath_eval_string("title", c1) == "T1");

    // boolean + number
    CHECK(xpath_eval_boolean("title", c1) == true);
    CHECK(xpath_eval_number("count(p)", c1) == 2.0);

    // predicates: positional and boolean
    NodeSet first_p = xpath_eval_nodeset("p[1]", c1);
    CHECK(first_p.size() == 1);

    // id()
    NodeSet by_id = xpath_eval_nodeset("id('c2')", ctx);
    CHECK(by_id.size() == 1);
    CHECK(by_id.at(0)->name == "chapter");

    // attribute axis
    NodeSet attrs = xpath_eval_nodeset("@id", c1);
    CHECK(attrs.size() == 1);
    CHECK(attrs.at(0)->value == "c1");

    // comparison + string functions
    XPathContext c2;
    c2.context_node = chapters.at(1);
    c2.ids = &ids;
    CHECK(xpath_eval_boolean("@id = 'c2'", c2) == true);
    CHECK(xpath_eval_boolean("@id != 'c2'", c2) == false);
    CHECK(xpath_eval_string("concat(@id, '-', title)", c2) == "c2-T2");
    CHECK(xpath_eval_boolean("starts-with(@id, 'c')", c2) == true);
    CHECK(xpath_eval_boolean("contains(title, 'T')", c2) == true);
    CHECK(xpath_eval_boolean("not(contains(title, 'Z'))", c2) == true);
    CHECK(xpath_eval_string("normalize-space('  a   b  ')", c2) == "a b");
    CHECK(xpath_eval_string("name()", c2) == "chapter");
    CHECK(xpath_eval_string("local-name()", c2) == "chapter");

    // generate-id() stable & prefixed
    std::string gid = generate_id(book);
    CHECK(!gid.empty() && gid[0] == 'N');
    CHECK(generate_id(book) == gid); // stable across calls

    std::puts("xpath OK");
    return 0;
}
