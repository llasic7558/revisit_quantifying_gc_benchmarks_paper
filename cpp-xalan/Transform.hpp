// Transform.hpp — template matcher + instruction execution engine for
// cpp-xalan: the module that actually runs an XSL transform.
//
// Idiomatic C++ port of c-xalan's xsl_transform.c. Ports the algorithm of
// record (benchmarks/c-xalan/xsl_transform.c) faithfully: template
// selection (name-index + wildcard + "/" root templates, priority/
// last-declared-wins), apply-templates (select="." / explicit select /
// default-children branches), built-in default templates (element ->
// apply-templates to children, text -> copy), and every XslInstruction's
// execute() body, including several deliberately-preserved C quirks (see
// Transform.cpp's header comment for the full list: apply-templates always
// invokes matched template bodies with position()=1/last()=1 regardless of
// selection branch; built-in recursive fallback always resets mode to the
// default mode; AVT {expr} evaluation and apply-templates'/for-each's own
// `select` evaluation always use position()=1/last()=1; xsl:element/xsl:copy
// reset ctx_pos/ctx_size to 1/1 for their body but xsl:literal-element
// preserves the caller's; xsl:call-template preserves the caller's context
// node AND position/size, only the variable scope changes).
//
// This is a FUSED transform+serialize design: c-xalan builds an in-memory
// output DOMNode tree via xsl_transform() and serializes it afterward with a
// separate xml_serialize() pass. This port never materializes that output
// tree -- every XslInstruction::execute() appends directly to a single
// `std::string& out` accumulator, applying xml_serialize.c's exact escaping/
// void-element/empty-element conventions inline (see Transform.cpp's private
// append_escaped_text/append_escaped_attr/is_void_element_name, ported from
// Serialize.cpp) at the moment each piece of text or element markup would
// otherwise have been serialized.
#ifndef CPP_XALAN_TRANSFORM_HPP
#define CPP_XALAN_TRANSFORM_HPP

#include <string>
#include <vector>

#include "Dom.hpp"
#include "Stylesheet.hpp"
#include "XPath.hpp"

namespace cpp_xalan {

// Holds everything an XslInstruction::execute() body needs: the parsed
// stylesheet (for template lookup), the id() index, the current XPath
// evaluation context (context node/position/size/vars/ids), the current
// mutable variable/parameter scope, and the two workload counters (mirrors
// c-xalan's wl_xml_nodes_visited / wl_templates_matched globals, threaded
// explicitly here instead).
//
// `out_attrs` and `rtf_mode` are internal to this fused transform+serialize
// port -- no other module reads TransformContext's fields (it is an
// incomplete/forward-declared type everywhere outside Transform.cpp), so
// they are not part of a cross-module "vocabulary" contract. They exist
// because c-xalan threads two extra pieces of state implicitly through its
// `output` DOMNode* parameter that this fused, string-only design has to
// carry explicitly:
//   * out_attrs: while executing the body of an element under construction
//     (a literal result element, xsl:element, or an xsl:copy of an element
//     node), points at that element's in-progress attribute list, so
//     xsl:attribute and "xsl:copy of an attribute node" can append to it --
//     mirroring how c-xalan's exec_instructions appends directly to
//     `output->attrs` (the DOMNode currently being built) rather than to
//     the text/child stream. Null only at the very top level, before any
//     element has been entered (matches c-xalan's `output->type ==
//     NODE_ELEMENT` guard being false when `output` is the top-level
//     NODE_DOCUMENT result node).
//   * rtf_mode: true while evaluating an xsl:variable / xsl:param /
//     xsl:with-param / xsl:attribute body as a "result tree fragment" whose
//     text content is extracted (c-xalan builds a temporary <tmp> DOMNode
//     via exec_instructions(), then calls dom_text_content(tmp), which
//     concatenates only NODE_TEXT descendant values verbatim -- no
//     escaping, no tags/attrs). Every execute() body that would otherwise
//     append escaped text or emit element markup checks this flag instead.
struct TransformContext {
    const Stylesheet* ss = nullptr;
    const IdIndex* ids = nullptr;
    XPathContext xctx;
    VarScope* vars = nullptr;
    long* nodes_visited = nullptr;
    long* templates_matched = nullptr;

    std::vector<Attribute>* out_attrs = nullptr;
    bool rtf_mode = false;
};

// Run `doc` (the parsed source XML document) through `ss` and return the
// serialized HTML/XML result. Matches c-xalan's xsl_transform() + the
// subsequent xml_serialize() call, fused into one pass. `ids` is the
// pre-built id() index for `doc` (see IdIndex::build). `nodes_visited` /
// `templates_matched` are incremented in place (never reset), mirroring
// c-xalan's wl_xml_nodes_visited / wl_templates_matched globals.
std::string xsl_transform(const Node* doc, const Stylesheet& ss, const IdIndex* ids,
                           long& nodes_visited, long& templates_matched);

} // namespace cpp_xalan

#endif // CPP_XALAN_TRANSFORM_HPP
