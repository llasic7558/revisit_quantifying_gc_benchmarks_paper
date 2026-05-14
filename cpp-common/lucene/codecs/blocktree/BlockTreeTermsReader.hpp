#pragma once

// Mirrors Apache Lucene 9.7.0
//   org.apache.lucene.codecs.lucene90.blocktree.Lucene90BlockTreeTermsReader
// (renamed BlockTreeTermsReader per plan, namespace lucene::codecs::blocktree)
//
// A FieldsProducer that reads the block-tree terms dictionary (.tim + .tip +
// .tmd).  Per-field state is held in FieldReader objects.
//
// Reference Java source:
//   lucene/core/src/java/org/apache/lucene/codecs/lucene90/blocktree/
//     Lucene90BlockTreeTermsReader.java  (342 lines)
//
// Phase 2 Task 17.

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../FieldsProducer.hpp"
#include "../PostingsReaderBase.hpp"
#include "../SegmentReadState.hpp"
#include "../../store/IndexInput.hpp"

namespace lucene::codecs::blocktree {

class FieldReader;  // forward

/**
 * Read-side implementation of the block-tree terms dictionary.
 *
 * Opens .tmd (metadata), .tim (terms data), .tip (FST index) files.
 * Constructs a FieldReader per indexed field.
 */
class BlockTreeTermsReader : public lucene::codecs::FieldsProducer {
 public:
  // -------------------------------------------------------------------------
  // Constants (mirrors Java static fields)
  // -------------------------------------------------------------------------

  static constexpr const char* TERMS_EXTENSION       = "tim";
  static constexpr const char* TERMS_CODEC_NAME      = "BlockTreeTermsDict";
  static constexpr const char* TERMS_INDEX_EXTENSION = "tip";
  static constexpr const char* TERMS_INDEX_CODEC_NAME = "BlockTreeTermsIndex";
  static constexpr const char* TERMS_META_EXTENSION  = "tmd";
  static constexpr const char* TERMS_META_CODEC_NAME = "BlockTreeTermsMeta";

  static constexpr int VERSION_START   = 0;
  static constexpr int VERSION_CURRENT = VERSION_START;

  /** Number of output-flag bits packed into the low bits of FST arc outputs. */
  static constexpr int OUTPUT_FLAGS_NUM_BITS = 2;
  static constexpr int OUTPUT_FLAGS_MASK     = 0x3;
  static constexpr int OUTPUT_FLAG_IS_FLOOR  = 0x1;
  static constexpr int OUTPUT_FLAG_HAS_TERMS = 0x2;

  // -------------------------------------------------------------------------
  // Construction
  // -------------------------------------------------------------------------

  /**
   * Sole constructor.
   *
   * Opens .tmd / .tim / .tip, validates headers, reads per-field metadata,
   * builds FieldReader instances (each loading its FST from .tip).
   *
   * Mirrors Java: Lucene90BlockTreeTermsReader(PostingsReaderBase, SegmentReadState).
   */
  BlockTreeTermsReader(std::unique_ptr<PostingsReaderBase> postingsReader,
                       const SegmentReadState& state);

  // -------------------------------------------------------------------------
  // FieldsProducer / Fields API
  // -------------------------------------------------------------------------

  /** Returns field names in lexicographic order. */
  std::vector<std::string> names() const override;

  /** Returns the Terms (FieldReader) for the given field, or nullptr. */
  std::shared_ptr<lucene::index::Terms> terms(const std::string& field) override;

  /** Returns the FieldReader for the given field, or nullptr. */
  std::shared_ptr<FieldReader> getField(const std::string& name) const {
    auto it = fieldMap_.find(name);
    return it == fieldMap_.end() ? nullptr : it->second;
  }

  /** Number of indexed fields. */
  int size() const override;

  /** Close the reader and release resources. */
  void close() override;

  /** Verify checksums of .tim and .tip files. */
  void checkIntegrity() override;

  // -------------------------------------------------------------------------
  // Package-visible members (accessed by FieldReader, SegmentTermsEnum, etc.)
  // -------------------------------------------------------------------------

  std::string segment_;
  int version_{0};

  std::unique_ptr<PostingsReaderBase> postingsReader_;

  /** Open handle on .tim (terms data). */
  std::shared_ptr<lucene::store::IndexInput> termsIn_;

  /** Open handle on .tip (FST index). */
  std::shared_ptr<lucene::store::IndexInput> indexIn_;

 private:
  /** Per-field readers (keyed by field name). */
  std::map<std::string, std::shared_ptr<FieldReader>> fieldMap_;

  /** Field names in lexicographic order (for Fields::names()). */
  std::vector<std::string> fieldList_;
};

}  // namespace lucene::codecs::blocktree
