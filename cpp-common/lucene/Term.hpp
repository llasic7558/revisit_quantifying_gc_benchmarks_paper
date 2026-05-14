#ifndef CPP_COMMON_LUCENE_TERM_HPP
#define CPP_COMMON_LUCENE_TERM_HPP

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/index/Term.java

#include "BytesRef.hpp"
#include <memory>
#include <string>

namespace lucene {

class Term {
public:
    std::string field;
    std::shared_ptr<BytesRef> bytes;

    Term(const std::string& field, std::shared_ptr<BytesRef> bytes);
    Term(const std::string& field, const std::string& text);

    bool equals(const Term& other) const;
    int  compareTo(const Term& other) const;
    std::string text() const;
};

}  // namespace lucene

#endif
