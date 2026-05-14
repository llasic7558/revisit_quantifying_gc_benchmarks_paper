#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace cppluindex {

/**
 * Parsed fields from a single line-doc line.
 * Format: <title>\t<date>\t<body>
 */
struct LinedocFields {
  std::string path;        // == title field
  int64_t modified;        // hash or derived from date string
  std::string contents;    // == body field
};

/**
 * Parse a single line-doc line into LinedocFields.
 *
 * Format: <title>\t<date>\t<body>
 * - If fewer than 3 tab-delimited fields, returns std::nullopt.
 * - If line is empty or starts with newline, returns std::nullopt.
 * - Trailing \r\n are stripped from body.
 * - For Phase 8 simplicity, modified is just the line number (deterministic).
 *
 * @param line    The input line (may include \n)
 * @param lineNumber  For deterministic modified field generation (1-indexed)
 * @return        std::nullopt if malformed, else LinedocFields
 */
std::optional<LinedocFields> parseLinedoc(const std::string& line,
                                          int64_t lineNumber);

}  // namespace cppluindex
