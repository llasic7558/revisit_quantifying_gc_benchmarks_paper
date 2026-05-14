#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/FST.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// READ-SIDE ONLY.  Writer side (FSTCompiler, addNode, freezeTail, etc.)
// deferred to Phase 4.  See TODO(Phase 4) markers below.

#include "BytesReader.hpp"
#include "BytesStore.hpp"
#include "FSTStore.hpp"
#include "Outputs.hpp"
#include "../../BytesRef.hpp"
#include "../../IOException.hpp"
#include "../../store/DataInput.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace lucene::util::fst {

// Forward declaration for writer side
class FSTCompiler;

/**
 * Finite state transducer (read-only) backed by compact byte storage.
 *
 * Specialised for output type = lucene::BytesRef (Java: FST<BytesRef>).
 *
 * Java: FST<T> — here T is fixed to BytesRef.
 */
class FST {
 public:
  // -------------------------------------------------------------------------
  // Constants
  // -------------------------------------------------------------------------

  /** Allowed range of each int input label. */
  enum class InputType { BYTE1, BYTE2, BYTE4 };

  static constexpr int BIT_FINAL_ARC             = 1 << 0;
  static constexpr int BIT_LAST_ARC              = 1 << 1;
  static constexpr int BIT_TARGET_NEXT           = 1 << 2;
  static constexpr int BIT_STOP_NODE             = 1 << 3;
  static constexpr int BIT_ARC_HAS_OUTPUT        = 1 << 4;
  static constexpr int BIT_ARC_HAS_FINAL_OUTPUT  = 1 << 5;

  /** Flags byte that marks a fixed-length-arc node for binary search. */
  static constexpr int8_t ARCS_FOR_BINARY_SEARCH   = static_cast<int8_t>(BIT_ARC_HAS_FINAL_OUTPUT);
  /** Flags byte that marks a fixed-length-arc node for direct addressing. */
  static constexpr int8_t ARCS_FOR_DIRECT_ADDRESSING = static_cast<int8_t>(1 << 6);

  /** Virtual label used to represent the "end" / epsilon arc. */
  static constexpr int END_LABEL = -1;

  // -------------------------------------------------------------------------
  // Arc
  // -------------------------------------------------------------------------

  /**
   * A single arc of the FST.
   *
   * Java: FST.Arc<T> inner class (public).
   */
  struct Arc {
    // Arc fields
    int    label          = 0;
    BytesRef output;
    int64_t target        = 0;
    int8_t  flags         = 0;
    BytesRef nextFinalOutput;
    int64_t nextArc       = 0;
    int8_t  nodeFlags     = 0;

    // Fixed-length-arc fields (valid only when bytesPerArc != 0)
    int     bytesPerArc   = 0;
    int64_t posArcsStart  = 0;
    int     arcIdx        = 0;
    int     numArcs       = 0;

    // Direct-addressing-node fields (nodeFlags == ARCS_FOR_DIRECT_ADDRESSING)
    int64_t bitTableStart = 0;
    int     firstLabel    = 0;
    int     presenceIndex = 0;

    Arc() = default;

    Arc& copyFrom(const Arc& other) {
      label           = other.label;
      target          = other.target;
      flags           = other.flags;
      output          = other.output;
      nextFinalOutput = other.nextFinalOutput;
      nextArc         = other.nextArc;
      nodeFlags       = other.nodeFlags;
      bytesPerArc     = other.bytesPerArc;
      posArcsStart    = other.posArcsStart;
      arcIdx          = other.arcIdx;
      numArcs         = other.numArcs;
      bitTableStart   = other.bitTableStart;
      firstLabel      = other.firstLabel;
      presenceIndex   = other.presenceIndex;
      return *this;
    }

    bool flag(int f) const { return (flags & f) != 0; }
    bool isLast()  const { return flag(BIT_LAST_ARC); }
    bool isFinal() const { return flag(BIT_FINAL_ARC); }

    int    getLabel()    const { return label; }
    const BytesRef& getOutput()    const { return output; }
    int64_t getTarget()  const { return target; }
    int8_t  getFlags()   const { return flags; }
    const BytesRef& getNextFinalOutput() const { return nextFinalOutput; }
    int64_t getNextArc() const { return nextArc; }
    int8_t  getNodeFlags() const { return nodeFlags; }
    int     getBytesPerArc()  const { return bytesPerArc; }
    int64_t getPosArcsStart() const { return posArcsStart; }
    int     getArcIdx()  const { return arcIdx; }
    int     getNumArcs() const { return numArcs; }
    int64_t getBitTableStart() const { return bitTableStart; }
    int     getFirstLabel() const { return firstLabel; }
  };

  // -------------------------------------------------------------------------
  // Construction (read path)
  // -------------------------------------------------------------------------

  /**
   * Load a previously saved FST using an OnHeapFSTStore (default).
   * maxBlockBits = 30 (fits up to 1 GB in a paged BytesStore).
   */
  FST(lucene::store::DataInput& metaIn,
      lucene::store::DataInput& in,
      std::shared_ptr<Outputs> outputs);

  /**
   * Load a previously saved FST with a caller-supplied FSTStore.
   */
  FST(lucene::store::DataInput& metaIn,
      lucene::store::DataInput& in,
      std::shared_ptr<Outputs> outputs,
      std::unique_ptr<FSTStore> fstStore);

  // -------------------------------------------------------------------------
  // Read API
  // -------------------------------------------------------------------------

  /** Returns true if arc's target node has any outgoing arcs. */
  static bool targetHasArcs(const Arc& arc) { return arc.target > 0; }

  /** Fill a virtual "start" arc (empty incoming arc to the root node). */
  Arc& getFirstArc(Arc& arc);

  /**
   * Follow `follow` and read the FIRST arc of its target node.
   * Modifies `arc` in-place and returns it.
   */
  Arc& readFirstTargetArc(const Arc& follow, Arc& arc, BytesReader& in);

  /**
   * Start reading arcs from an absolute node address.
   * Modifies `arc` in-place and returns it.
   */
  Arc& readFirstRealTargetArc(int64_t nodeAddress, Arc& arc, BytesReader& in);

  /**
   * Advance `arc` to the next sibling arc.
   * Modifies `arc` in-place and returns it.
   */
  Arc& readNextArc(Arc& arc, BytesReader& in);

  /**
   * Advance to the next real (non-fake) arc.
   */
  Arc& readNextRealArc(Arc& arc, BytesReader& in);

  /**
   * Read an arc by index within a ARCS_FOR_BINARY_SEARCH node.
   */
  Arc& readArcByIndex(Arc& arc, BytesReader& in, int idx);

  /**
   * Read a present arc from a ARCS_FOR_DIRECT_ADDRESSING node by rangeIndex.
   */
  Arc& readArcByDirectAddressing(Arc& arc, BytesReader& in, int rangeIndex);

  /**
   * Read the last arc from a ARCS_FOR_DIRECT_ADDRESSING node.
   */
  Arc& readLastArcByDirectAddressing(Arc& arc, BytesReader& in);

  /**
   * Follow `follow` and read the LAST arc of its target node.
   */
  Arc& readLastTargetArc(const Arc& follow, Arc& arc, BytesReader& in);

  /**
   * Find the arc leaving `follow`'s target with the given label.
   * Returns nullptr (via optional) if not found; otherwise fills `arc` and returns &arc.
   * We represent "not found" by returning false and leaving arc unmodified.
   *
   * NOTE: To match Java semantics (returns null or the Arc), this returns a pointer to
   * `arc` on success, or nullptr on failure.
   */
  Arc* findTargetArc(int labelToMatch, const Arc& follow, Arc& arc, BytesReader& in);

  /** Read label according to inputType. */
  int readLabel(lucene::store::DataInput& in);

  /** Returns a BytesReader for traversal (positioned at 0, reads in reverse). */
  std::unique_ptr<BytesReader> getBytesReader();

  // -------------------------------------------------------------------------
  // Accessors
  // -------------------------------------------------------------------------

  InputType getInputType() const { return inputType_; }
  const std::shared_ptr<Outputs>& getOutputs() const { return outputs_; }
  bool hasEmptyOutput() const { return emptyOutput_.has_value(); }
  const BytesRef& getEmptyOutput() const { return *emptyOutput_; }
  int64_t getStartNode() const { return startNode_; }

  // -------------------------------------------------------------------------
  // Writer side — Phase 4
  // -------------------------------------------------------------------------

  /**
   * Construct an empty FST for building (writer side).
   * Java: FST(inputType, outputs, bytesPageBits)
   */
  FST(InputType inputType, std::shared_ptr<Outputs> outputs, int bytesPageBits);

  /** Set the empty-string output (called when input.length == 0). */
  void setEmptyOutput(const lucene::BytesRef& v);

  /** Finish building: record the root node address and trim BytesStore. */
  void finish(int64_t newStartNode);

  /** Return (writable) BytesStore for use by FSTCompiler. */
  BytesStore* getBytes() { return bytes_.get(); }

  int64_t ramBytesUsed() const;

  /**
   * Serialize the FST to (metaOut, dataOut).
   * Mirrors Java: FST.save(DataOutput metaOut, DataOutput out).
   *
   * metaOut receives the codec header, empty-output flag, inputType, startNode,
   * and byte count. dataOut receives the raw BytesStore bytes.
   *
   * Phase 4 Task 8.
   */
  void save(lucene::store::DataOutput& metaOut, lucene::store::DataOutput& dataOut);

  /** Number of bytes needed to represent presence bits for labelRange arcs. */
  static int getNumPresenceBytes(int labelRange) { return (labelRange + 7) >> 3; }

 private:
  // -------------------------------------------------------------------------
  // Private helpers
  // -------------------------------------------------------------------------

  static bool flag(int flags, int bit) { return (flags & bit) != 0; }

  void readPresenceBytes(Arc& arc, BytesReader& in);

  Arc& readArc(Arc& arc, BytesReader& in);

  int64_t readUnpackedNodeTarget(BytesReader& in);

  void seekToNextNode(BytesReader& in);

  Arc& readArcByDirectAddressing(Arc& arc, BytesReader& in, int rangeIndex, int presenceIndex);

  // FSTCompiler needs access to private members (bytes_, outputs_, inputType_, etc.)
  friend class FSTCompiler;

  // -------------------------------------------------------------------------
  // Data members
  // -------------------------------------------------------------------------

  InputType inputType_    = InputType::BYTE1;
  int64_t   startNode_    = -1;
  int       version_      = 0;
  std::optional<BytesRef> emptyOutput_;

  std::shared_ptr<Outputs> outputs_;
  std::unique_ptr<FSTStore> fstStore_;
  std::unique_ptr<BytesStore> bytes_;  // only non-null when built from scratch (Phase 4 writer)

  // Virtual node addresses
  static constexpr int64_t FINAL_END_NODE    = -1;
  static constexpr int64_t NON_FINAL_END_NODE = 0;

  // File format
  static constexpr int VERSION_START         = 6;
  static constexpr int VERSION_LITTLE_ENDIAN = 8;
  static constexpr int VERSION_CURRENT       = VERSION_LITTLE_ENDIAN;
};

}  // namespace lucene::util::fst
