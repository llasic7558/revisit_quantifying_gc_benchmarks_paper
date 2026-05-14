#include "QueryParser.hpp"
#include "TermQuery.hpp"
#include <cstdio>
#include <memory>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    cpplusearch::QueryParser p("body");

    // Standard single-token query.
    auto q = p.parse("Jaagsiekte");
    CHECK(q != nullptr);
    auto tq = std::dynamic_pointer_cast<cpplusearch::TermQuery>(q);
    CHECK(tq != nullptr);
    if (tq) {
        CHECK(tq->term().field == "body");
        CHECK(tq->term().bytes->utf8ToString() == "jaagsiekte");  // lowercased
    }

    // Whitespace-wrapped.
    auto q2 = p.parse("  jester  ");
    auto tq2 = std::dynamic_pointer_cast<cpplusearch::TermQuery>(q2);
    CHECK(tq2 != nullptr);
    if (tq2) CHECK(tq2->term().bytes->utf8ToString() == "jester");

    // Mixed case.
    auto q3 = p.parse("CMB");
    auto tq3 = std::dynamic_pointer_cast<cpplusearch::TermQuery>(q3);
    CHECK(tq3 != nullptr);
    if (tq3) CHECK(tq3->term().bytes->utf8ToString() == "cmb");

    // Empty -> nullptr.
    CHECK(p.parse("") == nullptr);
    CHECK(p.parse("   \t  \n  ") == nullptr);

    // Single-char term.
    auto q4 = p.parse("a");
    auto tq4 = std::dynamic_pointer_cast<cpplusearch::TermQuery>(q4);
    CHECK(tq4 != nullptr);
    if (tq4) CHECK(tq4->term().bytes->utf8ToString() == "a");

    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
