#include "QueryParser.hpp"
#include "BytesRef.hpp"
#include "FastCharStream.hpp"
#include "Term.hpp"
#include <cctype>
#include <memory>
#include <utility>

namespace cpplusearch {

QueryParser::QueryParser(std::string defaultField)
    : defaultField_(std::move(defaultField)) {}

// Inline the single-token tokenizer. FastCharStream is used so readChar (the
// hot method) is exercised on the Phase γ path even though the tokenization
// logic is simpler than the JavaCC-generated one.
std::shared_ptr<lucene::Query> QueryParser::parse(const std::string& queryText) {
    lucene::FastCharStream cs(queryText);

    // Skip leading ASCII whitespace.
    while (!cs.eof() && std::isspace(static_cast<unsigned char>(cs.peekChar()))) {
        cs.readChar();
    }
    if (cs.eof()) return nullptr;

    // Collect the token (up to next whitespace or EOF).
    std::string token;
    while (!cs.eof() && !std::isspace(static_cast<unsigned char>(cs.peekChar()))) {
        token.push_back(cs.readChar());
    }

    // Lowercase ASCII. DaCapo lusearch queries are ASCII — if a non-ASCII
    // term surfaces, Phase δ will add ICU lowering.
    for (auto& c : token) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }

    if (token.empty()) return nullptr;

    auto bytes = std::make_shared<lucene::BytesRef>(token);
    lucene::Term t(defaultField_, bytes);
    return std::make_shared<TermQuery>(std::move(t));
}

}  // namespace cpplusearch
