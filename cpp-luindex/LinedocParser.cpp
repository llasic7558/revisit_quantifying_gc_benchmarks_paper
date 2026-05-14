#include "LinedocParser.hpp"

#include <sstream>
#include <optional>

namespace cppluindex {

std::optional<LinedocFields> parseLinedoc(const std::string& line,
                                          int64_t lineNumber) {
  // Empty or whitespace-only line
  if (line.empty()) {
    return std::nullopt;
  }

  // Find first tab (title separator)
  size_t tab1 = line.find('\t');
  if (tab1 == std::string::npos) {
    return std::nullopt;
  }

  // Find second tab (date separator)
  size_t tab2 = line.find('\t', tab1 + 1);
  if (tab2 == std::string::npos) {
    return std::nullopt;
  }

  // Extract title (from start to first tab)
  std::string title = line.substr(0, tab1);

  // Extract date (from first tab + 1 to second tab)
  std::string date = line.substr(tab1 + 1, tab2 - (tab1 + 1));

  // Extract body (from second tab + 1 to end)
  std::string body = line.substr(tab2 + 1);

  // Strip trailing \r\n from body (like c-luindex does)
  while (!body.empty() &&
         (body.back() == '\n' || body.back() == '\r')) {
    body.pop_back();
  }

  // For Phase 8 simplicity, use line number as modified (deterministic).
  // This avoids needing to parse the date string.
  LinedocFields fields;
  fields.path = title;
  fields.modified = lineNumber;
  fields.contents = body;

  return fields;
}

}  // namespace cppluindex
