// Dom.hpp — DOM Node tree + XML parser for cpp-xalan.
//
// Idiomatic C++ port of c-xalan's DOMNode + xml_parser.c. Ports the algorithm
// of record (benchmarks/c-xalan/xml_parser.c) faithfully: xml_parse,
// parse_element, parse_content, parse_attr_value, parse_name, decode_entity,
// and the DOM helpers. IdIndex/build_id_index/generate_id_str belong to the
// XPath module (a later task) and are NOT declared here.
#ifndef CPP_XALAN_DOM_HPP
#define CPP_XALAN_DOM_HPP

#include <memory>
#include <string>
#include <vector>

namespace cpp_xalan {

enum class NodeType { Document, Element, Text, Attribute };

struct Attribute { std::string name; std::string value; };

class Node {
public:
    NodeType type;
    std::string name;                              // tag or attr name ("" if none)
    std::string value;                             // text/attr value ("" if none)
    Node* parent = nullptr;                        // non-owning back-pointer
    std::vector<std::unique_ptr<Node>> children;
    std::vector<Attribute> attrs;
    int node_id = 0;                               // monotonic, for generate-id()

    Node(NodeType t, std::string n, std::string v);
    Node* add_child(std::unique_ptr<Node> c);      // sets c->parent, returns raw ptr
    void  add_attr(std::string n, std::string v);
    const std::string* get_attr(const std::string& n) const;  // nullptr if absent
    std::string text_content() const;              // concatenated descendant text
};

std::unique_ptr<Node> xml_parse(const std::string& text);   // returns Document node

} // namespace cpp_xalan

#endif // CPP_XALAN_DOM_HPP
