#include "Scorer.hpp"

namespace lucene {

int Scorer::docID() const {
    // const_cast: Java's DocIdSetIterator.docID() is effectively const but
    // the iterator() accessor isn't declared const (it must return a mutable
    // reference so callers can advance). Mirror Java's behavior.
    return const_cast<Scorer*>(this)->iterator().docID();
}

}  // namespace lucene
