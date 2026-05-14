#include "FastCharStream.hpp"
#include <stdexcept>
#include <utility>

namespace lucene {

FastCharStream::FastCharStream(std::string text)
    : text_(std::move(text)), pos_(0), line_(1), column_(0) {}

// Transliterated from Lucene's FastCharStream.readChar. Java's version
// buffers + refills from a Reader; ours has the whole string in memory so
// "refill" is a no-op. The line/column bookkeeping mirrors Java.
char FastCharStream::readChar() {
    if (pos_ >= text_.size()) {
        refill();  // no-op for in-memory; still called to match shape
        if (pos_ >= text_.size()) {
            throw std::out_of_range("FastCharStream::readChar at EOF");
        }
    }
    char c = text_[pos_++];
    if (c == '\n') {
        line_++;
        column_ = 0;
    } else {
        column_++;
    }
    return c;
}

char FastCharStream::peekChar() {
    if (pos_ >= text_.size()) return '\0';
    return text_[pos_];
}

bool FastCharStream::eof() const {
    return pos_ >= text_.size();
}

// In Java this reads from the underlying Reader into the buffer; ours is
// a no-op because all text is already in memory. Kept as a named method
// so any future cpp-common/lucene/ consumer that streams from a file can
// override.
void FastCharStream::refill() {}

}  // namespace lucene
