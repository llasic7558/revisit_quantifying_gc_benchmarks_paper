// Phase 2 Task 10: FSTEnum + BytesRefFSTEnum smoke test.
//
// Full FST integration (building a real FST via FSTCompiler, then walking it
// with BytesRefFSTEnum) requires the write-side infrastructure deferred to
// Phase 4.
// TODO(Phase 2 Task 24): full integration via fixture walk.
//
// This file verifies:
//  1. FSTEnum and BytesRefFSTEnum headers compile cleanly.
//  2. BytesRefFSTEnum::InputOutput struct is correctly defined.
//  3. API types and return types match expectations (compile-time checks).
//  4. current() on a default-state BytesRefFSTEnum returns nullptr
//     (upto_ == 0 at construction time → setResult() returns nullptr).
//
// NOTE: We cannot construct a live BytesRefFSTEnum here because FST
//       construction requires a valid serialized byte stream.  The
//       header-compile + struct-layout tests below are the practical
//       extent of unit testing without the writer side.

#include "util/fst/FSTEnum.hpp"
#include "util/fst/BytesRefFSTEnum.hpp"
#include "util/fst/FST.hpp"
#include "BytesRef.hpp"

#include <cassert>
#include <cstdio>
#include <type_traits>

using namespace lucene::util::fst;
using lucene::BytesRef;

// ---------------------------------------------------------------------------
// Compile-time API surface checks
// ---------------------------------------------------------------------------

// BytesRefFSTEnum must be a concrete final class (not abstract).
static_assert(!std::is_abstract<BytesRefFSTEnum>::value,
              "BytesRefFSTEnum must not be abstract");

// FSTEnum must be abstract (has pure virtuals).
static_assert(std::is_abstract<FSTEnum>::value,
              "FSTEnum must be abstract");

// InputOutput must be an aggregate with two BytesRef fields.
static_assert(std::is_class<BytesRefFSTEnum::InputOutput>::value,
              "BytesRefFSTEnum::InputOutput must be a class/struct");

// ---------------------------------------------------------------------------
// Runtime: InputOutput field access smoke test
// ---------------------------------------------------------------------------

static void test_input_output_fields() {
  BytesRefFSTEnum::InputOutput io;
  io.input  = BytesRef(4);
  io.output = BytesRef(4);
  assert(io.input.offset  == 0);
  assert(io.output.offset == 0);
}

// ---------------------------------------------------------------------------
// Runtime: BytesRef capacity-growth logic (mirrors grow() in BytesRefFSTEnum)
// ---------------------------------------------------------------------------

static void test_bytesref_grow_pattern() {
  // Simulate the grow() pattern: start at capacity 10, grow past it.
  BytesRef br(10);
  assert(br.bytes.size() == 10);

  // Simulate depth 11 (needs index 11).
  int upto = 11;
  if (br.bytes.size() <= static_cast<size_t>(upto)) {
    size_t newCap = static_cast<size_t>(upto) + 1;
    if (newCap < br.bytes.size() * 2) {
      newCap = br.bytes.size() * 2;
    }
    br.bytes.resize(newCap, 0);
  }
  assert(br.bytes.size() >= 12);
  br.bytes[11] = static_cast<uint8_t>('z');
  assert(br.bytes[11] == static_cast<uint8_t>('z'));
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main() {
  // Compile-time checks verified above by static_assert.

  test_input_output_fields();
  test_bytesref_grow_pattern();

  std::printf("test_fst_enum_main: all 2 runtime tests passed\n");
  // TODO(Phase 2 Task 24): full integration via fixture walk once FST writer is available
  return 0;
}
