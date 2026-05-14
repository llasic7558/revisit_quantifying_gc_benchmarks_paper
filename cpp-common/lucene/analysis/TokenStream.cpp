#include "analysis/TokenStream.hpp"

#include "analysis/tokenattributes/PackedTokenAttributeImpl.hpp"
#include "util/AttributeFactory.hpp"
#include <memory>
#include <utility>

// Force-include PackedTokenAttributeImpl.o in any binary that links
// TokenStream.o. Without this, the linker omits the .o from the static library
// because no symbol from it is directly referenced, and the static-init
// registrar (g_packed_token_registrar in PackedTokenAttributeImpl.cpp) never
// runs — leaving DefaultAttributeFactory with an empty registry.
//
// The static object below is defined in TokenStream.o (which IS always pulled
// in because TokenStream.cpp has externally-visible symbols like
// TokenStream::incrementToken's vtable). Creating a PackedTokenAttributeImpl
// here forces the linker to include PackedTokenAttributeImpl.o.
namespace {
struct PackedTokenAttributeImplForceLink {
  PackedTokenAttributeImplForceLink() {
    // Instantiate once to trigger linkage of PackedTokenAttributeImpl.o and
    // its g_packed_token_registrar.  The instance is immediately discarded;
    // its sole purpose is to pull in the translation unit.
    lucene::analysis::tokenattributes::PackedTokenAttributeImpl dummy;
    (void)dummy;
  }
};
static PackedTokenAttributeImplForceLink g_force_link;
}  // namespace

namespace lucene::analysis {

TokenStream::TokenStream()
    : lucene::util::AttributeSource(lucene::util::AttributeFactory::getDefault()) {}

TokenStream::TokenStream(std::shared_ptr<lucene::util::AttributeFactory> factory)
    : lucene::util::AttributeSource(std::move(factory)) {}

TokenStream::TokenStream(const lucene::util::AttributeSource& source)
    : lucene::util::AttributeSource(source) {}

void TokenStream::end() {
  endAttributes();
}

void TokenStream::reset() {
  // default: no-op
}

void TokenStream::close() {
  // default: no-op
}

}  // namespace lucene::analysis
