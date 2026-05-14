#include "LinedocParser.hpp"

#include <cstdio>

static int g_pass = 0;
static int g_fail = 0;

static void check(bool cond, const char* name) {
  if (cond) {
    std::printf("  PASS  %s\n", name);
    ++g_pass;
  } else {
    std::printf("  FAIL  %s\n", name);
    ++g_fail;
  }
}

int main() {
  std::printf("=== LinedocParser Unit Tests ===\n\n");

  // Test 1: Valid line with all three fields
  {
    std::printf("Test 1: Valid line (Hamlet\\t1601\\tTo be or not to be\\n)\n");
    auto result = cppluindex::parseLinedoc("Hamlet\t1601\tTo be or not to be\n", 1);
    check(result.has_value(), "parseLinedoc returns value");
    if (result) {
      check(result->path == "Hamlet", "path == 'Hamlet'");
      check(result->contents == "To be or not to be", "contents == 'To be or not to be'");
      check(result->modified == 1, "modified == lineNumber (1)");
    }
    std::printf("\n");
  }

  // Test 2: Empty line
  {
    std::printf("Test 2: Empty line\n");
    auto result = cppluindex::parseLinedoc("", 2);
    check(!result.has_value(), "parseLinedoc returns nullopt for empty line");
    std::printf("\n");
  }

  // Test 3: Line with only one tab (missing body)
  {
    std::printf("Test 3: Line with one tab (title\\tdate, no body)\n");
    auto result = cppluindex::parseLinedoc("title\tdate", 3);
    check(!result.has_value(), "parseLinedoc returns nullopt (missing body)");
    std::printf("\n");
  }

  // Test 4: Line with no tabs
  {
    std::printf("Test 4: Line with no tabs\n");
    auto result = cppluindex::parseLinedoc("notabs", 4);
    check(!result.has_value(), "parseLinedoc returns nullopt (no tabs)");
    std::printf("\n");
  }

  // Test 5: Line with embedded tabs in body
  {
    std::printf("Test 5: Line with embedded tabs in body (A\\tB\\tC\\tD)\n");
    auto result = cppluindex::parseLinedoc("A\tB\tC\tD\n", 5);
    check(result.has_value(), "parseLinedoc returns value");
    if (result) {
      check(result->path == "A", "path == 'A'");
      check(result->contents == "C\tD", "contents == 'C\\tD' (body preserves embedded tab)");
      check(result->modified == 5, "modified == lineNumber (5)");
    }
    std::printf("\n");
  }

  // Test 6: Line with trailing \r\n
  {
    std::printf("Test 6: Line with trailing \\r\\n\n");
    auto result = cppluindex::parseLinedoc("Title\tDate\tBody text\r\n", 6);
    check(result.has_value(), "parseLinedoc returns value");
    if (result) {
      check(result->path == "Title", "path == 'Title'");
      check(result->contents == "Body text", "contents == 'Body text' (stripped \\r\\n)");
      check(result->modified == 6, "modified == lineNumber (6)");
    }
    std::printf("\n");
  }

  // Test 7: Line with only trailing \r
  {
    std::printf("Test 7: Line with only trailing \\r\n");
    auto result = cppluindex::parseLinedoc("Path\t2020\tSome content\r", 7);
    check(result.has_value(), "parseLinedoc returns value");
    if (result) {
      check(result->contents == "Some content", "contents stripped of \\r");
    }
    std::printf("\n");
  }

  // Test 8: Line with only trailing \n
  {
    std::printf("Test 8: Line with only trailing \\n\n");
    auto result = cppluindex::parseLinedoc("Path\t2020\tSome content\n", 8);
    check(result.has_value(), "parseLinedoc returns value");
    if (result) {
      check(result->contents == "Some content", "contents stripped of \\n");
    }
    std::printf("\n");
  }

  // Test 9: Different line numbers generate different modified values
  {
    std::printf("Test 9: Line numbers affect modified field\n");
    auto r1 = cppluindex::parseLinedoc("A\tB\tC\n", 100);
    auto r2 = cppluindex::parseLinedoc("A\tB\tC\n", 200);
    check(r1.has_value() && r2.has_value(), "both parse successfully");
    check(r1->modified == 100, "first has modified == 100");
    check(r2->modified == 200, "second has modified == 200");
    std::printf("\n");
  }

  // Summary
  std::printf("=== Summary ===\n");
  std::printf("%d passed, %d failed\n", g_pass, g_fail);

  return (g_fail == 0) ? 0 : 1;
}
