// Serialize.hpp — DOM subtree -> HTML/XML string, for cpp-xalan.
//
// Idiomatic C++ port of c-xalan's xml_serialize.c. Ports the algorithm of
// record (benchmarks/c-xalan/xml_serialize.c) faithfully: recursive element
// walk, attribute emission in declaration order, text/attribute escaping,
// empty-element handling, and HTML-output-method special-casing (void
// elements, disable-output-escaping "#raw" text nodes) exactly as the C
// does.
#ifndef CPP_XALAN_SERIALIZE_HPP
#define CPP_XALAN_SERIALIZE_HPP

#include <string>

#include "Dom.hpp"

namespace cpp_xalan {

// Serialize `node` (and its subtree) to an HTML/XML string, matching
// c-xalan's xml_serialize() output byte-for-byte.
std::string xml_serialize(const Node* node);

} // namespace cpp_xalan

#endif // CPP_XALAN_SERIALIZE_HPP
