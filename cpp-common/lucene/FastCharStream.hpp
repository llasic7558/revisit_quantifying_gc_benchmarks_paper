#ifndef CPP_COMMON_LUCENE_FAST_CHAR_STREAM_HPP
#define CPP_COMMON_LUCENE_FAST_CHAR_STREAM_HPP

// Mirrors Apache Lucene 9.7.0
//   queryparser/src/java/org/apache/lucene/queryparser/charstream/FastCharStream.java
// HOT: readChar 29 samples, refill 17 samples (REACHABLE_SET §2).
// Ported from Lucene's buffered-reader-backed char stream. The cpp-lusearch
// variant reads from a std::string (the query text already in memory) — no
// stream/file indirection. This matches QueryParser.parse(String) usage.

#include <cstddef>
#include <string>
#include <stdexcept>

namespace lucene {

class FastCharStream {
public:
    explicit FastCharStream(std::string text);

    // Returns the next char. Throws std::out_of_range at EOF.
    char readChar();

    // Peek a char without consuming. Returns '\0' at EOF.
    char peekChar();

    bool eof() const;

    // Position/line/column accessors for error messages. Minimal.
    int getLine()   const { return line_; }
    int getColumn() const { return column_; }

private:
    std::string text_;
    std::size_t pos_;
    int         line_;
    int         column_;

    void refill();  // hot in Java; trivial no-op here (all text in memory)
};

}  // namespace lucene

#endif
