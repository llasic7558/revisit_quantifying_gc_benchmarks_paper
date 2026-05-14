#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace cppluindex {

/**
 * Options for running Luindex indexing.
 */
struct LuindexOptions {
  std::vector<std::string> inputFiles;  // Input line-doc files
  std::string outputDir;                 // Output index directory
  int32_t iterations = 1;                // Number of iterations (Phase 8: always 1)
};

/**
 * Run the Luindex indexing driver.
 *
 * For each input file:
 *   - Opens as std::ifstream
 *   - Parses each line via parseLinedoc
 *   - Constructs Document with fields: path (StringField, stored),
 *     contents (TextField, indexed), modified (StoredField, int64_t)
 *   - Calls writer.addDocument(doc)
 *
 * Single commit at end (DaCapo pattern).
 * Returns the total number of documents indexed.
 *
 * @param opts  Configuration (input files, output dir, iterations)
 * @return      Total document count indexed
 * @throws      lucene::IOException on I/O errors
 */
int64_t runLuindex(const LuindexOptions& opts);

}  // namespace cppluindex
