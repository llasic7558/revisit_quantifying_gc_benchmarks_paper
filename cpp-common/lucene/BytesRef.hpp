#ifndef CPP_COMMON_LUCENE_BYTESREF_HPP
#define CPP_COMMON_LUCENE_BYTESREF_HPP

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/BytesRef.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace lucene {

class BytesRef {
public:
    std::vector<uint8_t> bytes;     // populated only in owned mode
    int offset;
    int length;

    // Slice mode: when slice_ptr != nullptr, the logical bytes live in
    // `[slice_ptr, slice_ptr + length)`, owned externally (typically by a
    // BytesArena). `bytes` is left empty in slice mode. The caller is
    // responsible for ensuring the BytesRef does not outlive the storage.
    const uint8_t* slice_ptr = nullptr;

    BytesRef();
    explicit BytesRef(int capacity);
    BytesRef(const std::vector<uint8_t>& b);
    BytesRef(const std::vector<uint8_t>& b, int off, int len);
    explicit BytesRef(const std::string& utf8);

    // Slice-mode factory: construct a BytesRef referring to externally-owned
    // bytes. The caller must guarantee `[p, p + len)` outlives this object.
    static BytesRef fromArenaPtr(const uint8_t* p, int len);

    // Returns a pointer to the logical first byte regardless of mode.
    const uint8_t* data() const {
        return slice_ptr ? slice_ptr : bytes.data() + offset;
    }

    bool bytesEquals(const BytesRef& other) const;
    int  compareTo(const BytesRef& other) const;
    std::size_t hashCode() const;
    std::string utf8ToString() const;

    // Deep copy: returns a new BytesRef whose byte array is independent of `src`.
    static BytesRef deepCopyOf(const BytesRef& src);

    // Comparison operators (lexicographic, unsigned byte order)
    bool operator==(const BytesRef& other) const { return compareTo(other) == 0; }
    bool operator!=(const BytesRef& other) const { return compareTo(other) != 0; }
    bool operator< (const BytesRef& other) const { return compareTo(other) <  0; }
    bool operator<=(const BytesRef& other) const { return compareTo(other) <= 0; }
    bool operator> (const BytesRef& other) const { return compareTo(other) >  0; }
    bool operator>=(const BytesRef& other) const { return compareTo(other) >= 0; }
};

}  // namespace lucene

// Provide lucene::util namespace alias for compatibility with interface declarations
namespace lucene::util {
using BytesRef = lucene::BytesRef;
}  // namespace lucene::util

#endif
