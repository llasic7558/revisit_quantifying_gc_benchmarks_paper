#include "Term.hpp"
#include <memory>
#include <utility>

namespace lucene {

Term::Term(const std::string& f, std::shared_ptr<BytesRef> b)
    : field(f), bytes(std::move(b)) {}

Term::Term(const std::string& f, const std::string& text)
    : field(f), bytes(std::make_shared<BytesRef>(text)) {}

bool Term::equals(const Term& other) const {
    if (field != other.field) return false;
    if (!bytes || !other.bytes) return bytes == other.bytes;
    return bytes->bytesEquals(*other.bytes);
}

int Term::compareTo(const Term& other) const {
    int f = field.compare(other.field);
    if (f != 0) return f < 0 ? -1 : 1;
    return bytes->compareTo(*other.bytes);
}

std::string Term::text() const {
    return bytes ? bytes->utf8ToString() : std::string();
}

}  // namespace lucene
