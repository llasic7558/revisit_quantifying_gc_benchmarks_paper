#include "IntsRef.hpp"

namespace lucene {

IntsRef::IntsRef() : offset(0), length(0) {}
IntsRef::IntsRef(int capacity) : ints(static_cast<std::size_t>(capacity), 0),
                                 offset(0), length(0) {}
IntsRef::IntsRef(const std::vector<int32_t>& v)
    : ints(v), offset(0), length(static_cast<int>(v.size())) {}
IntsRef::IntsRef(const std::vector<int32_t>& v, int off, int len)
    : ints(v), offset(off), length(len) {}
IntsRef::IntsRef(std::initializer_list<int32_t> list)
    : ints(list), offset(0), length(static_cast<int>(list.size())) {}

bool IntsRef::intsEquals(const IntsRef& other) const {
    if (length != other.length) return false;
    for (int i = 0; i < length; i++) {
        if (ints[static_cast<std::size_t>(offset + i)] !=
            other.ints[static_cast<std::size_t>(other.offset + i)]) return false;
    }
    return true;
}

int IntsRef::compareTo(const IntsRef& other) const {
    int minLen = length < other.length ? length : other.length;
    for (int i = 0; i < minLen; i++) {
        int32_t a = ints[static_cast<std::size_t>(offset + i)];
        int32_t b = other.ints[static_cast<std::size_t>(other.offset + i)];
        if (a != b) return a < b ? -1 : 1;
    }
    return length - other.length;
}

}  // namespace lucene
