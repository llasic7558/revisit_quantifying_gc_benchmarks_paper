#include "BulkScorer.hpp"

namespace lucene {

// Out-of-line destructor: anchors the BulkScorer vtable in this TU.
// Matches the pattern in DocIdSetIterator.cpp (which has a real advance() body).
BulkScorer::~BulkScorer() = default;

}  // namespace lucene
