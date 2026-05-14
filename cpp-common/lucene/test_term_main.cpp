#include "Term.hpp"
#include "BytesRef.hpp"
#include <cstdio>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    // Convenience ctor with text
    {
        lucene::Term t("body", "hello");
        CHECK(t.field == "body");
        CHECK(t.text() == "hello");
        CHECK(t.bytes != nullptr);
    }
    // shared_ptr ctor
    {
        auto br = std::make_shared<lucene::BytesRef>("world");
        lucene::Term t("title", br);
        CHECK(t.field == "title");
        CHECK(t.bytes.get() == br.get());  // shares the same BytesRef
    }
    // equals: same field, same bytes
    {
        lucene::Term a("body", "hello"), b("body", "hello"), c("body", "world"), d("title", "hello");
        CHECK(a.equals(b));
        CHECK(!a.equals(c));
        CHECK(!a.equals(d));
    }
    // compareTo: field first, then bytes
    {
        lucene::Term a("body", "zzz"), b("title", "aaa");
        CHECK(a.compareTo(b) < 0);  // body < title lexicographically
        lucene::Term c("body", "aaa"), d("body", "zzz");
        CHECK(c.compareTo(d) < 0);
    }
    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
