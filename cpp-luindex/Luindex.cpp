#include "Luindex.hpp"

#include <fstream>
#include <memory>

#include "LinedocParser.hpp"

// cpp-common Phase 1-7 Lucene stack
// (headers are in cpp-common/lucene/, and CMake adds that directory to our include path)
#include "index/IndexWriter.hpp"
#include "index/IndexWriterConfig.hpp"
#include "analysis/standard/StandardAnalyzer.hpp"
#include "document/Document.hpp"
#include "document/StringField.hpp"
#include "document/TextField.hpp"
#include "document/StoredField.hpp"
#include "store/NIOFSDirectory.hpp"

namespace cppluindex {

using namespace lucene::index;
using namespace lucene::analysis::standard;
using namespace lucene::document;
using namespace lucene::store;

int64_t runLuindex(const LuindexOptions& opts) {
  // Construct analyzer.
  // DaCapo's Luindex.java uses StandardAnalyzer (the standard Lucene
  // analyzer for English text). Phase 9 Task 4 fixed the integration
  // bug (Tokenizer reset() seek/clear ordering) that previously forced
  // WhitespaceAnalyzer.
  auto analyzer = std::make_shared<lucene::analysis::standard::StandardAnalyzer>();

  // Construct IndexWriterConfig
  auto config = std::make_shared<IndexWriterConfig>(analyzer);
  config->setOpenMode(OpenMode::CREATE);

  // Construct NIOFSDirectory
  auto directory = std::make_shared<NIOFSDirectory>(opts.outputDir);

  // Construct IndexWriter
  IndexWriter writer(directory, config);

  int64_t docCount = 0;
  int64_t lineNum = 0;

  // Process each input file
  for (const auto& filePath : opts.inputFiles) {
    std::ifstream file(filePath);
    if (!file) {
      std::fprintf(stderr, "ERROR: cannot open '%s'\n", filePath.c_str());
      continue;
    }

    std::string line;
    while (std::getline(file, line)) {
      ++lineNum;

      // Parse line
      auto fields = parseLinedoc(line, lineNum);
      if (!fields) {
        continue;
      }

      // Build Document with three fields
      Document doc;

      // path: StringField, indexed but not tokenized, stored
      doc.add(std::make_shared<StringField>(
          "path", fields->path, /*stored=*/true));

      // contents: TextField, tokenized and indexed, NOT stored.
      // Matches DaCapo Luindex.java's Field.Store.NO. Phase 9 Tasks 3+4
      // fixed the field-lookup + analyzer-reset bugs that previously
      // forced stored=true.
      doc.add(std::make_shared<TextField>(
          "contents", fields->contents, /*stored=*/false));

      // modified: StoredField, just stored (not indexed)
      doc.add(std::make_shared<StoredField>(
          "modified", fields->modified));

      // Add document to writer
      writer.addDocument(doc);
      ++docCount;
    }
  }

  // Single commit at end (DaCapo pattern)
  writer.commit();
  writer.close();

  return docCount;
}

}  // namespace cppluindex
