#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/FSTEnum.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// READ-SIDE ONLY.  Full traversal machinery for walking an FST
// label-by-label with backtracking.

#include "FST.hpp"
#include "BytesReader.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace lucene::util::fst {

/**
 * Can next() and advance() through the terms in an FST.
 *
 * Java: FSTEnum<T> — specialised here for output type = BytesRef.
 *
 * @lucene.experimental
 */
class FSTEnum {
 public:
  explicit FSTEnum(FST& fst);
  virtual ~FSTEnum() = default;

 protected:
  FST& fst_;

  // Per-level arcs (depth = upto).  arcs_[0] is the virtual root arc.
  // Grown on demand by grow() / incr().
  std::vector<FST::Arc> arcs_;

  // Cumulative outputs at each depth.
  std::vector<lucene::BytesRef> output_;

  const lucene::BytesRef& NO_OUTPUT_;
  std::unique_ptr<BytesReader> fstReader_;

  int upto_        = 0;
  int targetLength_ = 0;

  // ------------------------------------------------------------------
  // Abstract interface — overridden by BytesRefFSTEnum
  // ------------------------------------------------------------------

  virtual int  getTargetLabel()          = 0;
  virtual int  getCurrentLabel()         = 0;
  virtual void setCurrentLabel(int label) = 0;
  virtual void grow()                    = 0;

  // ------------------------------------------------------------------
  // Traversal methods
  // ------------------------------------------------------------------

  void doNext();
  void doSeekCeil();
  void doSeekFloor();
  bool doSeekExact();

 private:
  // ------------------------------------------------------------------
  // Private helpers
  // ------------------------------------------------------------------

  void rewindPrefix();
  void incr();
  void pushFirst();
  void pushLast();

  FST::Arc& getArc(int idx);

  // Seek-ceil sub-helpers
  FST::Arc* doSeekCeilArrayDirectAddressing(FST::Arc& arc, int targetLabel,
                                             BytesReader& in);
  FST::Arc* doSeekCeilArrayPacked(FST::Arc& arc, int targetLabel,
                                   BytesReader& in);
  FST::Arc* doSeekCeilList(FST::Arc& arc, int targetLabel);

  // Seek-floor sub-helpers
  FST::Arc* doSeekFloorArrayDirectAddressing(FST::Arc& arc, int targetLabel,
                                              BytesReader& in);
  FST::Arc* doSeekFloorArrayPacked(FST::Arc& arc, int targetLabel,
                                    BytesReader& in);
  FST::Arc* doSeekFloorList(FST::Arc& arc, int targetLabel);

  FST::Arc* backtrackToFloorArc(FST::Arc& arc, int targetLabel,
                                  BytesReader& in);
  void findNextFloorArcDirectAddressing(FST::Arc& arc, int targetLabel,
                                         BytesReader& in);
  void findNextFloorArcBinarySearch(FST::Arc& arc, int targetLabel,
                                     BytesReader& in);

  // Binary search over a ARCS_FOR_BINARY_SEARCH node.
  // Returns index >= 0 on exact match; -(insertionPoint+1) otherwise.
  int binarySearch(FST::Arc& arc, int targetLabel, BytesReader& in);

  // Peek the label of the next arc without consuming it.
  int readNextArcLabel(FST::Arc& arc, BytesReader& in);
};

}  // namespace lucene::util::fst
