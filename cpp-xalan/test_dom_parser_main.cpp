// test_dom_parser_main.cpp
#include "Dom.hpp"
#include "test_check.hpp"
#include <cstdio>
using namespace cpp_xalan;

int main() {
    auto doc = xml_parse("<r a=\"1\" b=\"x&amp;y\"><c>hi</c><c/></r>");
    CHECK(doc->type == NodeType::Document);
    Node* r = doc->children.at(0).get();
    CHECK(r->type == NodeType::Element && r->name == "r");
    CHECK(r->attrs.size() == 2);
    CHECK(*r->get_attr("a") == "1");
    CHECK(*r->get_attr("b") == "x&y");            // entity decoded
    CHECK(r->get_attr("missing") == nullptr);
    CHECK(r->children.size() == 2);
    Node* c0 = r->children.at(0).get();
    CHECK(c0->name == "c" && c0->text_content() == "hi");
    CHECK(c0->parent == r);                       // back-pointer set
    // node_id monotonic and positive
    CHECK(r->node_id > 0 && c0->node_id > r->node_id);
    std::puts("dom_parser OK");
    return 0;
}
