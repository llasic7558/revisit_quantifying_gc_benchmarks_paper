#include "BytesRef.hpp"
#include <cstdio>
#include <cstring>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // Default ctor is empty
    {
        lucene::BytesRef b;
        CHECK(b.length == 0);
        CHECK(b.offset == 0);
    }
    // From UTF-8 string
    {
        lucene::BytesRef b("hello");
        CHECK(b.length == 5);
        CHECK(b.offset == 0);
        CHECK(b.bytes[0] == 'h');
        CHECK(b.utf8ToString() == "hello");
    }
    // bytesEquals
    {
        lucene::BytesRef a("abc"), b("abc"), c("abd");
        CHECK(a.bytesEquals(b));
        CHECK(!a.bytesEquals(c));
    }
    // compareTo (byte-wise lexicographic)
    {
        lucene::BytesRef a("abc"), b("abd"), c("abc");
        CHECK(a.compareTo(b) < 0);
        CHECK(b.compareTo(a) > 0);
        CHECK(a.compareTo(c) == 0);
    }
    // shared_ptr usage (Phase α uses shared_ptr on heap)
    {
        auto sp = std::make_shared<lucene::BytesRef>("lucene");
        CHECK(sp->length == 6);
    }
    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
