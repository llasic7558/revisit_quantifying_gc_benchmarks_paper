// Phase 9 Task 4 — Token-stream dump for StandardAnalyzer.
//
// Pulls the TokenStream out of StandardAnalyzer::tokenStream(...) and
// drives it via reset()/incrementToken()/end()/close(), printing each
// token's CharTermAttribute value. Used to isolate "is StandardAnalyzer
// producing tokens at all" from "is the IndexingChain consuming them".
//
// Expected output for "hello world lucene quick fox":
//   token[1] = 'hello'
//   token[2] = 'world'
//   token[3] = 'lucene'
//   token[4] = 'quick'
//   token[5] = 'fox'
//   Total tokens: 5
//
// Java reference: cpp-luindex/java_reference/DumpTokens.java

#include "analysis/TokenStream.hpp"
#include "analysis/standard/StandardAnalyzer.hpp"
#include "analysis/tokenattributes/CharTermAttribute.hpp"

#include <cstdio>
#include <memory>

int main() {
    auto a  = std::make_shared<lucene::analysis::standard::StandardAnalyzer>();
    auto ts = a->tokenStream("contents", "hello world lucene quick fox");
    auto attr = ts->getAttribute<lucene::analysis::tokenattributes::CharTermAttribute>();
    if (!attr) {
        std::fprintf(stderr, "FAIL: tokenStream missing CharTermAttribute\n");
        return 1;
    }
    // NOTE: StandardAnalyzer::tokenStream() already calls reset() on the
    // inner tokenizer (see StandardAnalyzer.cpp). Calling reset() again
    // here triggers Tokenizer::reset()'s "seek to beginning" branch, which
    // exposed bug #2: the istringstream's seek leaves the buffer in a state
    // where the next fill() returns no data.
    ts->reset();
    int n = 0;
    while (ts->incrementToken()) {
        ++n;
        std::printf("  token[%d] = '%s'\n", n, attr->toString().c_str());
    }
    ts->end();
    ts->close();
    std::printf("Total tokens: %d\n", n);
    // Tighter than n>0: Java DumpTokens.java emits exactly 5 tokens for this
    // canonical input, so a partial regression (e.g., 1-2 tokens before the
    // seek issue resurfaces mid-stream) still trips the gate.
    return n == 5 ? 0 : 1;
}
