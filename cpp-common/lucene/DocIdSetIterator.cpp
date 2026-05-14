#include "DocIdSetIterator.hpp"

namespace lucene {

// Default slow-path advance, transliterated from Lucene's
// DocIdSetIterator.slowAdvance(target): spin nextDoc() until doc >= target.
int DocIdSetIterator::advance(int target) {
    int doc;
    do {
        doc = nextDoc();
    } while (doc < target);
    return doc;
}

}  // namespace lucene
