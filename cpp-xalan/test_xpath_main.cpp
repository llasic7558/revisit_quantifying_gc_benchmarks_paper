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

    // ── VarScope: set/get string, set/get node, child-scope shadowing ──
    {
        VarScope root_scope;
        root_scope.set("greeting", "hello");
        root_scope.set_node("selfnode", book);

        CHECK(root_scope.get_string("greeting").has_value());
        CHECK(*root_scope.get_string("greeting") == "hello");
        CHECK(root_scope.get_node("selfnode") == book);
        // Unbound name: nullopt / nullptr in both directions.
        CHECK(!root_scope.get_string("nope").has_value());
        CHECK(root_scope.get_node("nope") == nullptr);
        // A node-only binding still returns "" (not nullopt) from
        // get_string -- see VarScope::get_string's doc comment.
        CHECK(root_scope.get_string("selfnode").has_value());
        CHECK(root_scope.get_string("selfnode")->empty());

        VarScope child_scope(&root_scope);
        child_scope.set("greeting", "hi"); // shadows the parent binding
        CHECK(*child_scope.get_string("greeting") == "hi");
        CHECK(*root_scope.get_string("greeting") == "hello"); // parent unaffected

        // Name only bound in the parent: child falls back to it.
        CHECK(child_scope.get_node("selfnode") == book);
        CHECK(!child_scope.get_string("nope").has_value());
    }

    // ── Attribute axis (@attr string, @* nodeset) + AttrNodeCache /
    //    private-id-space regression coverage ──
    {
        auto doc2 = xml_parse("<item someattr=\"val1\" other=\"val2\"/>");
        Node* item = doc2->children.at(0).get();

        XPathContext actx;
        actx.context_node = item;

        // @someattr as a string.
        CHECK(xpath_eval_string("@someattr", actx) == "val1");

        // @* as a nodeset: both synthetic attribute nodes come back.
        NodeSet all_attrs = xpath_eval_nodeset("@*", actx);
        CHECK(all_attrs.size() == 2);
        for (Node* a : all_attrs) {
            CHECK(a->type == NodeType::Attribute);
            CHECK(a->name == "someattr" || a->name == "other");
        }

        // Regression for Finding 2: evaluating the attribute axis must NOT
        // advance Dom.cpp's global g_next_node_id counter. Prove it by
        // constructing two ordinary nodes via the normal public
        // constructor -- one BEFORE, one AFTER a batch of attribute-axis
        // evaluations on a document with several attributes -- and
        // checking their ids are only 1 apart, exactly as they would be
        // with no attribute-axis evaluation in between at all. If the
        // attribute axis leaked into g_next_node_id, the second id would
        // be offset by however many synthetic attribute nodes got
        // manufactured in between.
        auto doc3 = xml_parse(
            "<root a=\"1\" b=\"2\" c=\"3\"><child x=\"4\" y=\"5\"/></root>");
        Node* root3 = doc3->children.at(0).get();
        Node* child3 = root3->children.at(0).get();

        auto before = std::make_unique<Node>(NodeType::Element, "probe-before", "");
        int before_id = before->node_id;

        XPathContext actx3;
        actx3.context_node = root3;
        NodeSet root_attrs = xpath_eval_nodeset("@*", actx3);
        CHECK(root_attrs.size() == 3);
        NodeSet root_attrs_again = xpath_eval_nodeset("@*", actx3); // cache hit path too
        CHECK(root_attrs_again.size() == 3);
        XPathContext cctx3;
        cctx3.context_node = child3;
        NodeSet child_attrs = xpath_eval_nodeset("@*", cctx3);
        CHECK(child_attrs.size() == 2);

        auto after = std::make_unique<Node>(NodeType::Element, "probe-after", "");
        int after_id = after->node_id;

        CHECK(after_id == before_id + 1);

        // And the synthetic attribute nodes themselves never collide with
        // (or overlap the range of) real, globally-counted node ids.
        for (Node* a : root_attrs) CHECK(a->node_id < 0);
        for (Node* a : child_attrs) CHECK(a->node_id < 0);
    }

    std::puts("xpath OK");
    return 0;
}
