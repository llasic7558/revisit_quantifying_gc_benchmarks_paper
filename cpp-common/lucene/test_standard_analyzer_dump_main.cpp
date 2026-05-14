/**
 * Phase 6 Task 14 — EXIT GATE
 *
 * Reads a TSV file where each line is: title\tdate\tbody
 * For each line, runs the cpp StandardAnalyzer on the body field and
 * prints one TSV row per token:
 *   doc_id \t term \t start \t end \t type
 *
 * Output is byte-identical to c-luindex/LuceneTokenStreamDumper --fields=tsmf
 * (Lucene 9.7.0 StandardAnalyzer).
 *
 * Usage: test_standard_analyzer_dump <input.txt>
 */

#include <cstdio>
#include <fstream>
#include <memory>
#include <string>

#include "analysis/TokenStream.hpp"
#include "analysis/standard/StandardAnalyzer.hpp"
#include "analysis/tokenattributes/CharTermAttribute.hpp"
#include "analysis/tokenattributes/OffsetAttribute.hpp"
#include "analysis/tokenattributes/TypeAttribute.hpp"

using namespace lucene::analysis;
using namespace lucene::analysis::standard;
using namespace lucene::analysis::tokenattributes;

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "Usage: %s <input.txt>\n", argv[0]);
    return 1;
  }

  std::ifstream infile(argv[1]);
  if (!infile.is_open()) {
    std::fprintf(stderr, "Cannot open: %s\n", argv[1]);
    return 1;
  }

  StandardAnalyzer analyzer;

  std::string line;
  int docId = 0;
  while (std::getline(infile, line)) {
    // Extract the 3rd tab-separated field (body), matching Java's
    // line.split("\t", 3) with parts[2] as body.
    std::string body;
    size_t firstTab = line.find('\t');
    if (firstTab == std::string::npos) {
      body = "";
    } else {
      size_t secondTab = line.find('\t', firstTab + 1);
      if (secondTab == std::string::npos) {
        body = "";
      } else {
        body = line.substr(secondTab + 1);
      }
    }

    auto ts = analyzer.tokenStream("contents", body);
    auto termAtt = ts->getAttribute<CharTermAttribute>();
    auto offAtt  = ts->getAttribute<OffsetAttribute>();
    auto typeAtt = ts->getAttribute<TypeAttribute>();

    // Do NOT call ts->reset() here: StandardAnalyzer::tokenStream() already
    // calls tokenizer->reset() internally. Calling reset() again on the
    // returned filter would re-read the (now-exhausted) istringstream,
    // clearing the UTF-16 buffer and producing zero tokens.
    while (ts->incrementToken()) {
      std::string term   = termAtt->toString();
      int32_t startOff   = offAtt->startOffset();
      int32_t endOff     = offAtt->endOffset();
      std::string type   = std::string(typeAtt->type());

      std::printf("%d\t%s\t%d\t%d\t%s\n",
                  docId,
                  term.c_str(),
                  startOff,
                  endOff,
                  type.c_str());
    }
    ts->end();
    ts->close();

    docId++;
  }

  return 0;
}
