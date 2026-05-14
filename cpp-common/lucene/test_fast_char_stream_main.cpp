#include "FastCharStream.hpp"
#include <cstdio>
#include <stdexcept>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)

int main() {
    lucene::FastCharStream s("abc\ndef");

    CHECK(!s.eof());
    CHECK(s.peekChar() == 'a');
    CHECK(s.readChar() == 'a');
    CHECK(s.getColumn() == 1);
    CHECK(s.readChar() == 'b');
    CHECK(s.readChar() == 'c');
    CHECK(s.readChar() == '\n');
    CHECK(s.getLine() == 2);
    CHECK(s.getColumn() == 0);
    CHECK(s.readChar() == 'd');
    CHECK(s.readChar() == 'e');
    CHECK(s.readChar() == 'f');
    CHECK(s.eof());

    bool threw = false;
    try { s.readChar(); } catch (const std::out_of_range&) { threw = true; }
    CHECK(threw);

    // Empty stream.
    lucene::FastCharStream empty("");
    CHECK(empty.eof());
    CHECK(empty.peekChar() == '\0');

    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
