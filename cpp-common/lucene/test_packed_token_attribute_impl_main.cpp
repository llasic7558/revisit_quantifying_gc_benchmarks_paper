#include <cassert>
#include <cstdio>
#include <memory>
#include <stdexcept>

#include "analysis/tokenattributes/CharTermAttribute.hpp"
#include "analysis/tokenattributes/OffsetAttribute.hpp"
#include "analysis/tokenattributes/PackedTokenAttributeImpl.hpp"
#include "analysis/tokenattributes/PositionIncrementAttribute.hpp"
#include "analysis/tokenattributes/TypeAttribute.hpp"
#include "util/AttributeSource.hpp"

int main() {
  using namespace lucene::analysis::tokenattributes;

  // -------------------------------------------------------------------------
  // 1. All four addAttribute<> calls must return pointers to the SAME
  //    PackedTokenAttributeImpl instance.
  // -------------------------------------------------------------------------
  lucene::util::AttributeSource src;

  auto cta = src.addAttribute<CharTermAttribute>();
  auto oa  = src.addAttribute<OffsetAttribute>();
  auto pia = src.addAttribute<PositionIncrementAttribute>();
  auto ta  = src.addAttribute<TypeAttribute>();

  assert(cta != nullptr);
  assert(oa  != nullptr);
  assert(pia != nullptr);
  assert(ta  != nullptr);

  // All four should be the same underlying PackedTokenAttributeImpl.
  auto raw_cta = std::dynamic_pointer_cast<PackedTokenAttributeImpl>(cta);
  auto raw_oa  = std::dynamic_pointer_cast<PackedTokenAttributeImpl>(oa);
  auto raw_pia = std::dynamic_pointer_cast<PackedTokenAttributeImpl>(pia);
  auto raw_ta  = std::dynamic_pointer_cast<PackedTokenAttributeImpl>(ta);

  assert(raw_cta != nullptr && "CharTermAttribute impl is not PackedTokenAttributeImpl");
  assert(raw_oa  != nullptr && "OffsetAttribute impl is not PackedTokenAttributeImpl");
  assert(raw_pia != nullptr && "PositionIncrementAttribute impl is not PackedTokenAttributeImpl");
  assert(raw_ta  != nullptr && "TypeAttribute impl is not PackedTokenAttributeImpl");

  assert(raw_cta.get() == raw_oa.get()  && "CharTerm and Offset point to different impls");
  assert(raw_cta.get() == raw_pia.get() && "CharTerm and PosIncr point to different impls");
  assert(raw_cta.get() == raw_ta.get()  && "CharTerm and Type point to different impls");

  // -------------------------------------------------------------------------
  // 2. Set via one interface, observe via another.
  // -------------------------------------------------------------------------
  cta->copyBuffer("hello", 0, 5);
  assert(cta->length() == 5);
  assert(cta->toString() == "hello");

  oa->setOffset(0, 5);
  assert(oa->startOffset() == 0);
  assert(oa->endOffset() == 5);

  pia->setPositionIncrement(2);
  assert(pia->getPositionIncrement() == 2);

  ta->setType("ALPHANUM");
  assert(ta->type() == "ALPHANUM");

  // Cross-interface reads on the shared instance.
  assert(raw_cta->endOffset() == 5);
  assert(raw_cta->getPositionIncrement() == 2);
  assert(raw_cta->type() == "ALPHANUM");

  // -------------------------------------------------------------------------
  // 3. clearAttributes() resets all four attribute states.
  // -------------------------------------------------------------------------
  src.clearAttributes();

  assert(cta->length() == 0);
  assert(oa->startOffset() == 0);
  assert(oa->endOffset() == 0);
  assert(pia->getPositionIncrement() == 1);
  assert(ta->type() == std::string(lucene::analysis::tokenattributes::TypeAttribute::DEFAULT_TYPE));

  // -------------------------------------------------------------------------
  // 4. append() accumulates bytes.
  // -------------------------------------------------------------------------
  cta->setEmpty();
  cta->append('w');
  cta->append(std::string("orld"));
  assert(cta->length() == 5);
  assert(cta->toString() == "world");

  // -------------------------------------------------------------------------
  // 5. setOffset validation.
  // -------------------------------------------------------------------------
  bool threw = false;
  try {
    oa->setOffset(5, 3);  // end < start -> invalid
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  assert(threw && "setOffset(5,3) should throw");

  threw = false;
  try {
    oa->setOffset(-1, 3);  // negative start -> invalid
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  assert(threw && "setOffset(-1,3) should throw");

  // -------------------------------------------------------------------------
  // 6. setPositionIncrement validation.
  // -------------------------------------------------------------------------
  threw = false;
  try {
    pia->setPositionIncrement(-1);
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  assert(threw && "setPositionIncrement(-1) should throw");

  // -------------------------------------------------------------------------
  // 7. clone() produces an independent copy.
  // -------------------------------------------------------------------------
  cta->copyBuffer("abc", 0, 3);
  oa->setOffset(1, 4);
  pia->setPositionIncrement(3);
  ta->setType("SPECIAL");

  auto cloned_impl = raw_cta->clone();
  auto* cloned = dynamic_cast<PackedTokenAttributeImpl*>(cloned_impl.get());
  assert(cloned != nullptr);
  assert(cloned != raw_cta.get());

  assert(std::string(cloned->buffer(), static_cast<size_t>(cloned->length())) == "abc");
  assert(cloned->startOffset() == 1);
  assert(cloned->endOffset() == 4);
  assert(cloned->getPositionIncrement() == 3);
  assert(cloned->type() == "SPECIAL");

  // Modify original; clone should not change.
  cta->copyBuffer("XY", 0, 2);
  assert(std::string(cloned->buffer(), static_cast<size_t>(cloned->length())) == "abc");

  std::printf("test_packed_token_attribute_impl: PASS\n");
  return 0;
}
