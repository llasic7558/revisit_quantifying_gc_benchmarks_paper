// Instructions.hpp — concrete XslInstruction subclasses for cpp-xalan.
//
// One struct per XslType value implemented by c-xalan's xsl_parser.c (see
// benchmarks/c-xalan/xalan.h's XslType enum). XSL_TEMPLATE is represented
// by XslTemplate (Stylesheet.hpp), not an instruction subclass. XSL_WHEN /
// XSL_OTHERWISE are folded directly into Choose::whens / Choose::otherwise
// rather than being separate top-level subclasses, because
// convert_dom_to_xsl() in xsl_parser.c only ever attaches them as generic
// children of an XSL_CHOOSE node and xsl_transform.c's choose handler reads
// them structurally (by type) rather than as arbitrary executable
// instructions -- see Stylesheet.cpp's Choose-building code.
//
// execute() bodies are declared here but DEFINED in Transform.cpp (Task 6):
// they depend on XPath evaluation + template dispatch machinery that
// doesn't exist yet. Stylesheet.cpp provides temporary no-op stub
// definitions so this module builds and tests independently (see the "TEMP
// stubs" block at the end of that file, deleted by Task 6).
#ifndef CPP_XALAN_INSTRUCTIONS_HPP
#define CPP_XALAN_INSTRUCTIONS_HPP

#include <string>
#include <utility>
#include <vector>

#include "Stylesheet.hpp"

namespace cpp_xalan {

// xsl:value-of
struct ValueOf : XslInstruction {
    std::string select;
    void execute(TransformContext& tc, std::string& out) const override;
};

// xsl:apply-templates. `with_params` holds the nested xsl:with-param
// children (xsl:sort, if present, is parsed like c-xalan does but silently
// dropped -- it falls through convert_dom_to_xsl's "skip other xsl:
// instructions" default, matching the C exactly).
struct ApplyTemplates : XslInstruction {
    std::string select;
    std::string mode;
    InstrList with_params;
    void execute(TransformContext& tc, std::string& out) const override;
};

// xsl:for-each
struct ForEach : XslInstruction {
    std::string select;
    InstrList body;
    void execute(TransformContext& tc, std::string& out) const override;
};

// xsl:if
struct If : XslInstruction {
    std::string test;
    InstrList body;
    void execute(TransformContext& tc, std::string& out) const override;
};

// One <xsl:when> branch inside <xsl:choose>. Not a standalone
// XslInstruction: xsl_parser.c attaches XSL_WHEN/XSL_OTHERWISE as generic
// children of XSL_CHOOSE, but the interpreter (xsl_transform.c) reads them
// structurally, so Choose stores them directly instead of via InstrList.
struct WhenBranch {
    std::string test;
    InstrList body;
};

// xsl:choose. `otherwise` is empty if no xsl:otherwise child was present.
struct Choose : XslInstruction {
    std::vector<WhenBranch> whens;
    InstrList otherwise;
    void execute(TransformContext& tc, std::string& out) const override;
};

// Literal text: either an <xsl:text> element (literal = its text content,
// disable_output_escaping from the disable-output-escaping="yes" attribute)
// or a bare non-whitespace DOM text node found directly in a template body
// (literal = the text verbatim, disable_output_escaping = false). Matches
// the two xsl_node_create(XSL_TEXT, ...) call sites in convert_dom_to_xsl.
struct Text : XslInstruction {
    std::string literal;
    bool disable_output_escaping = false;
    void execute(TransformContext& tc, std::string& out) const override;
};

// xsl:attribute -- the dynamic attribute-construction instruction. NOT the
// same thing as a literal element's static attributes, which are captured
// directly on LiteralElement::attrs instead of as AttributeInstr nodes.
struct AttributeInstr : XslInstruction {
    std::string name;
    std::string select;
    InstrList body;
    void execute(TransformContext& tc, std::string& out) const override;
};

// xsl:element
struct ElementInstr : XslInstruction {
    std::string name;
    InstrList body;
    void execute(TransformContext& tc, std::string& out) const override;
};

// xsl:with-param (nested under xsl:apply-templates or xsl:call-template)
struct WithParam : XslInstruction {
    std::string name;
    std::string select;
    InstrList body;
    void execute(TransformContext& tc, std::string& out) const override;
};

// xsl:call-template
struct CallTemplate : XslInstruction {
    std::string name;
    InstrList with_params;
    void execute(TransformContext& tc, std::string& out) const override;
};

// xsl:param. Leading, consecutive xsl:param children of a template body are
// extracted into XslTemplate::params (name, select pairs) by xsl_parse(),
// matching xsl_parser.c's extract_params(). This class exists for
// XslType-enum completeness / any non-leading xsl:param that survives in a
// body's InstrList -- xsl_parse()'s normal template-param path never
// produces one.
struct Param : XslInstruction {
    std::string name;
    std::string select;
    InstrList body;
    void execute(TransformContext& tc, std::string& out) const override;
};

// xsl:variable
struct Variable : XslInstruction {
    std::string name;
    std::string select;
    InstrList body;
    void execute(TransformContext& tc, std::string& out) const override;
};

// xsl:copy
struct Copy : XslInstruction {
    InstrList body;
    void execute(TransformContext& tc, std::string& out) const override;
};

// xsl:number. format defaults to "1", level defaults to "single" (matching
// xsl_parser.c's `format ? format : "1"` / `level ? level : "single"`);
// count has no default -- an empty string means the count attribute was
// absent, matching XslNode::select == NULL in the C.
struct Number : XslInstruction {
    std::string format = "1";
    std::string level = "single";
    std::string count;
    void execute(TransformContext& tc, std::string& out) const override;
};

// xsl:message. c-xalan's xsl_parser.c deliberately skips xsl:message
// (convert_dom_to_xsl returns NULL for it: "skip messages"). This class
// exists only for XslType-enum completeness -- xsl_parse() never
// instantiates one.
struct Message : XslInstruction {
    InstrList body;
    void execute(TransformContext& tc, std::string& out) const override;
};

// A non-xsl: element (literal result element). Attributes are captured
// verbatim as (name, raw-attribute-value) pairs -- attribute-value-template
// ({expr} substitution) evaluation happens in execute() (Task 6), not at
// parse time, matching how xsl_parser.c stores the raw attribute value
// string without interpreting it.
struct LiteralElement : XslInstruction {
    std::string tag;
    std::vector<std::pair<std::string, std::string>> attrs;  // name -> raw AVT source text
    InstrList body;
    void execute(TransformContext& tc, std::string& out) const override;
};

} // namespace cpp_xalan

#endif // CPP_XALAN_INSTRUCTIONS_HPP
