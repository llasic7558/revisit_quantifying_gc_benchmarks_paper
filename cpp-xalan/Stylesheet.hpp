// Stylesheet.hpp — XSL stylesheet vocabulary: instruction hierarchy +
// parser entry point, for cpp-xalan.
//
// Idiomatic C++ port of c-xalan's xsl_parser.c data model (XslNode /
// XslType / Stylesheet / XslTemplate, see benchmarks/c-xalan/xalan.h).
// Ports the algorithm of record (benchmarks/c-xalan/xsl_parser.c)
// faithfully: dispatch on xsl:* element names, capture the same attributes
// per instruction kind, build the template name index and wildcard list
// identically (see Stylesheet.cpp). Idiomatic substitutions vs the C
// original:
//   - XslNode (tagged union + intrusive linked list) -> XslInstruction
//     virtual hierarchy + InstrList (vector<unique_ptr<XslInstruction>>)
//   - TmplIndex (256 hash buckets of un-named entries, re-validated by the
//     caller at lookup time) -> unordered_map<string, vector<int>> keyed by
//     the exact extracted element name; semantically equivalent (the C's
//     bucket entries carry no name and rely on the caller's match-pattern
//     re-check to filter collisions; a real map removes the possibility of
//     spurious candidates without changing observable behaviour)
//   - TRACKED_* allocation + xsl_free -> RAII / unique_ptr, no manual free
//
// execute() BODIES are NOT implemented here -- they depend on XPath
// evaluation and template dispatch machinery built in Task 6
// (Transform.cpp). This header only declares the virtual interface;
// Stylesheet.cpp provides temporary no-op stub definitions so this module
// builds and tests independently (see the "TEMP stubs" block at the end of
// Stylesheet.cpp, deleted by Task 6).
#ifndef CPP_XALAN_STYLESHEET_HPP
#define CPP_XALAN_STYLESHEET_HPP

#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace cpp_xalan {

// Defined in Transform.cpp (Task 6): holds XPath evaluation context,
// variable/parameter scope, id index, output accumulation, etc. Only a
// reference to it is needed to declare execute() -- no definition required
// here (see Stylesheet.cpp's TEMP stub block).
struct TransformContext;

// Base of the instruction hierarchy. One concrete subclass per XslType
// value c-xalan's xsl_parser.c implements (see Instructions.hpp). Owned
// exclusively via unique_ptr (InstrList below) -- no shared_ptr anywhere in
// this module.
struct XslInstruction {
    virtual ~XslInstruction() = default;
    virtual void execute(TransformContext& tc, std::string& out) const = 0;
};

using InstrList = std::vector<std::unique_ptr<XslInstruction>>;

// One <xsl:template>. Mirrors c-xalan's XslTemplate, except `params` holds
// (name, select) pairs directly rather than a linked XslNode chain: these
// are the leading xsl:param children extracted from the template body by
// xsl_parse(), matching xsl_parser.c's extract_params().
struct XslTemplate {
    std::string match;
    std::string name;  // xsl:call-template target (match/name are mutually exclusive in valid XSLT)
    std::string mode;   // "" = default (no mode) mode
    InstrList body;
    std::vector<std::pair<std::string, std::string>> params;  // (name, select)
};

// A parsed stylesheet: templates in declaration order + lookup structures
// used by template matching (Task 6).
struct Stylesheet {
    std::vector<XslTemplate> templates;
    std::unordered_map<std::string, std::vector<int>> name_index;  // element name -> template indices, declaration order
    std::vector<int> wildcard_idxs;  // templates with match=="*" (see Stylesheet.cpp for exactly what counts as a wildcard)
};

// Parse `text` (an XSLT stylesheet, itself well-formed XML) into a
// Stylesheet: templates + instruction trees. Matches c-xalan's
// xsl_parse()/Stylesheet*.
std::unique_ptr<Stylesheet> xsl_parse(const std::string& text);

} // namespace cpp_xalan

#endif // CPP_XALAN_STYLESHEET_HPP
