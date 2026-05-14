#pragma once

#include <map>
#include <string>
#include <vector>
#include <stdexcept>

#include "DocValuesType.hpp"
#include "FieldInfo.hpp"
#include "IndexOptions.hpp"

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.FieldInfos.
// Collection of FieldInfo objects; indexed by name and by field number.
// has* aggregate flags are computed once at construction and cached.

namespace lucene::index {

class FieldInfos {
 public:
  /** Construct from a vector of FieldInfo values.
   *  Throws std::invalid_argument for duplicate field names or numbers. */
  explicit FieldInfos(std::vector<FieldInfo> infos);

  /** An instance without any fields. */
  static const FieldInfos EMPTY;

  // -----------------------------------------------------------------------
  // Aggregate has* flags (computed once at construction)
  // -----------------------------------------------------------------------
  bool hasFreq()         const { return hasFreq_; }
  bool hasPostings()     const { return hasPostings_; }
  bool hasProx()         const { return hasProx_; }
  bool hasPayloads()     const { return hasPayloads_; }
  bool hasOffsets()      const { return hasOffsets_; }
  bool hasVectors()      const { return hasVectors_; }
  bool hasNorms()        const { return hasNorms_; }
  bool hasDocValues()    const { return hasDocValues_; }
  bool hasPointValues()  const { return hasPointValues_; }
  bool hasVectorValues() const { return hasVectorValues_; }

  /** Returns number of fields. */
  int size() const { return static_cast<int>(byName_.size()); }

  /** Lookup by name; returns nullptr if not found. */
  const FieldInfo* fieldInfo(const std::string& name) const;

  /** Lookup by field number; returns nullptr if not found or number < 0. */
  const FieldInfo* fieldInfo(int number) const;

  // -----------------------------------------------------------------------
  // Iteration — yields fields in ascending field-number order
  // -----------------------------------------------------------------------
  using const_iterator = std::vector<const FieldInfo*>::const_iterator;
  const_iterator begin() const { return ordered_.begin(); }
  const_iterator end()   const { return ordered_.end(); }

 private:
  // FieldInfo objects owned here.
  std::vector<FieldInfo> infos_;

  // Index structures (pointers into infos_).
  std::map<std::string, const FieldInfo*> byName_;
  std::vector<const FieldInfo*> byNumber_;  // indexed by field number; may have gaps (nullptr)
  std::vector<const FieldInfo*> ordered_;   // non-null entries in byNumber_ order

  // Cached aggregate flags.
  bool hasFreq_        = false;
  bool hasPostings_    = false;
  bool hasProx_        = false;
  bool hasPayloads_    = false;
  bool hasOffsets_     = false;
  bool hasVectors_     = false;
  bool hasNorms_       = false;
  bool hasDocValues_   = false;
  bool hasPointValues_ = false;
  bool hasVectorValues_ = false;

 public:
  // ===========================================================================
  // Minimal Builder — Phase 5 Task 13
  //
  // Accumulates FieldInfo objects by name, assigning sequential field numbers.
  // Mirrors the core getOrAdd() / add() / finish() contract of Java's
  // FieldInfos.Builder; skips global FieldNumbers recycling (Phase 5
  // simplification — each IndexingChain manages its own field numbers).
  // ===========================================================================
  class Builder {
   public:
    Builder() = default;

    /**
     * Look up or create a FieldInfo for the given field name.
     * On the first call for a name, a FieldInfo is created with the supplied
     * parameters and assigned the next available field number.
     * Subsequent calls for the same name return the existing FieldInfo pointer
     * (parameters are ignored after first registration).
     *
     * Returns a mutable pointer owned by this Builder; the pointer remains
     * valid for the lifetime of this Builder.
     */
    FieldInfo* getOrAdd(const std::string& name,
                        IndexOptions indexOptions,
                        bool storeTermVector,
                        bool omitNorms,
                        bool storePayloads,
                        DocValuesType docValuesType,
                        int pointDimensionCount,
                        int pointIndexDimensionCount,
                        int pointNumBytes,
                        int vectorDimension);

    /**
     * Explicit add of a pre-built FieldInfo (mirrors Java Builder::add).
     * The FieldInfo is cloned; the Builder assigns the next available number if
     * fi.getFieldNumber() < 0.
     * Returns a pointer to the stored copy.
     */
    FieldInfo* add(const FieldInfo& fi);

    /**
     * Look up a previously-added field by name, or nullptr if not found.
     */
    FieldInfo* get(const std::string& name);

    /**
     * Materialise the accumulated fields as a read-only FieldInfos.
     * May be called more than once (each call returns a fresh snapshot).
     */
    FieldInfos finish() const;

    /** True if no fields have been added yet. */
    bool empty() const { return byName_.empty(); }

    /** Number of fields registered so far. */
    int size() const { return static_cast<int>(byName_.size()); }

   private:
    // Stable storage: owned FieldInfo objects.
    // We use std::map so iteration is in insertion order by key (sorted by
    // field name) and pointers into values remain stable.
    std::map<std::string, FieldInfo> byName_;
    int nextFieldNumber_ = 0;
  };
};

}  // namespace lucene::index
