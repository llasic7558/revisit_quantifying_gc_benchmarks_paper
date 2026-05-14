#ifndef CPP_LUSEARCH_READER_UTIL_HPP
#define CPP_LUSEARCH_READER_UTIL_HPP

// Mirrors the subset of Apache Lucene 9.7.0 org.apache.lucene.index.ReaderUtil
// that cpp-lusearch uses. cpp-lusearch has one leaf so all helpers reduce to 0.

#include <cstdint>

namespace cpplusearch {

namespace ReaderUtil {

// Global doc_id → leaf index. cpp-lusearch has one leaf so this always
// returns 0. HOT in Lucene (5 samples at .subIndex) but trivial here.
inline int subIndex(int /*docId*/, int /*numLeaves*/) { return 0; }

}  // namespace ReaderUtil

}  // namespace cpplusearch

#endif
