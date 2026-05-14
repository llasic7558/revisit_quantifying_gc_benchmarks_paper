// Phase 2 Task 24 — Fixture walk integration test.
//
// Opens a Lucene 9.7.0 index (created by FixtureBuilder.java) and walks:
//   - Fields (indexed fields only)
//   - Terms + Postings (doc IDs, freqs, positions)
//   - Stored fields
//   - Norms
//
// Produces canonical output matching DumpAll.java on stdout.
//
// Usage:
//   cpp_common_lucene_test_phase2_fixture_walk <index_dir>
//
// Exit codes:
//   0 — success (dump produced; caller diffs against .expected.txt)
//   1 — failure (error opening or reading index)

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <utility>

// Store
#include "store/IOContext.hpp"
#include "store/NIOFSDirectory.hpp"

// Index
#include "DocIdSetIterator.hpp"
#include "index/FieldInfos.hpp"
#include "index/FieldInfo.hpp"
#include "index/IndexOptions.hpp"
#include "index/NumericDocValues.hpp"
#include "index/PostingsEnum.hpp"
#include "index/SegmentCommitInfo.hpp"
#include "index/SegmentInfo.hpp"
#include "index/SegmentInfos.hpp"
#include "index/StoredFieldVisitor.hpp"
#include "index/Terms.hpp"
#include "index/TermsEnum.hpp"

// Codecs
#include "codecs/FieldsProducer.hpp"
#include "codecs/NormsProducer.hpp"
#include "codecs/SegmentReadState.hpp"
#include "codecs/StoredFieldsReader.hpp"
#include "codecs/lucene90/Lucene90FieldInfosFormat.hpp"
#include "codecs/lucene90/Lucene90NormsFormat.hpp"
#include "codecs/lucene90/Lucene90PostingsFormat.hpp"
#include "codecs/lucene90/Lucene90SegmentInfoFormat.hpp"
#include "codecs/lucene90/compressing/Lucene90CompressingStoredFieldsFormat.hpp"
#include "codecs/lucene95/Lucene95Codec.hpp"

// BytesRef
#include "BytesRef.hpp"

namespace fs = std::filesystem;

using lucene::store::IOContext;
using lucene::store::NIOFSDirectory;
using lucene::index::FieldInfo;
using lucene::index::FieldInfos;
using lucene::index::IndexOptions;
using lucene::index::SegmentCommitInfo;
using lucene::index::SegmentInfo;
using lucene::index::SegmentInfos;
using lucene::index::StoredFieldVisitor;
using lucene::codecs::SegmentReadState;
using lucene::codecs::lucene90::Lucene90FieldInfosFormat;
using lucene::codecs::lucene90::Lucene90NormsFormat;
using lucene::codecs::lucene90::Lucene90PostingsFormat;
using lucene::codecs::lucene90::Lucene90SegmentInfoFormat;
using lucene::codecs::lucene90::compressing::Lucene90CompressingStoredFieldsFormat;
using lucene::codecs::lucene90::compressing::CompressionMode;
using lucene::codecs::lucene95::Lucene95Codec;

static constexpr int NO_MORE_DOCS = lucene::DocIdSetIterator::NO_MORE_DOCS;

// ---------------------------------------------------------------------------
// StoredFieldVisitor implementation that collects field values
// ---------------------------------------------------------------------------

struct CollectedField {
  std::string name;
  enum class Type { STRING, INT, LONG, FLOAT, DOUBLE, BINARY } type;
  std::string strValue;
  int64_t     intValue = 0;
  float       floatValue = 0.0f;
  double      doubleValue = 0.0;
  std::vector<uint8_t> binaryValue;
};

class CollectingVisitor : public StoredFieldVisitor {
 public:
  std::vector<CollectedField> fields;

  Status needsField(const FieldInfo& /*fi*/) override {
    return Status::YES;
  }

  void stringField(const FieldInfo& fi, const std::string& value) override {
    CollectedField f;
    f.name = fi.getName();
    f.type = CollectedField::Type::STRING;
    f.strValue = value;
    fields.push_back(std::move(f));
  }

  void intField(const FieldInfo& fi, int value) override {
    CollectedField f;
    f.name = fi.getName();
    f.type = CollectedField::Type::INT;
    f.intValue = value;
    fields.push_back(std::move(f));
  }

  void longField(const FieldInfo& fi, int64_t value) override {
    CollectedField f;
    f.name = fi.getName();
    f.type = CollectedField::Type::LONG;
    f.intValue = value;
    fields.push_back(std::move(f));
  }

  void floatField(const FieldInfo& fi, float value) override {
    CollectedField f;
    f.name = fi.getName();
    f.type = CollectedField::Type::FLOAT;
    f.floatValue = value;
    fields.push_back(std::move(f));
  }

  void doubleField(const FieldInfo& fi, double value) override {
    CollectedField f;
    f.name = fi.getName();
    f.type = CollectedField::Type::DOUBLE;
    f.doubleValue = value;
    fields.push_back(std::move(f));
  }

  void binaryField(const FieldInfo& fi, const std::vector<uint8_t>& value) override {
    CollectedField f;
    f.name = fi.getName();
    f.type = CollectedField::Type::BINARY;
    f.binaryValue = value;
    fields.push_back(std::move(f));
  }
};

// ---------------------------------------------------------------------------
// Helper: hex encode bytes
// ---------------------------------------------------------------------------

static std::string hexEncode(const uint8_t* data, size_t len) {
  static const char hex[] = "0123456789abcdef";
  std::string out;
  out.reserve(len * 2);
  for (size_t i = 0; i < len; i++) {
    out += hex[(data[i] >> 4) & 0xF];
    out += hex[data[i] & 0xF];
  }
  return out;
}

// ---------------------------------------------------------------------------
// Helper: collect sorted field names
// ---------------------------------------------------------------------------

static std::vector<std::string> sortedFieldNames(const FieldInfos& fis) {
  std::vector<std::string> names;
  for (const FieldInfo* fi : fis) {
    names.push_back(fi->getName());
  }
  std::sort(names.begin(), names.end());
  return names;
}

// ---------------------------------------------------------------------------
// Walk a single segment
// ---------------------------------------------------------------------------

static void walkSegment(const std::string& segName,
                        int maxDoc,
                        const std::string& codecName,
                        const FieldInfos& fieldInfos,
                        lucene::codecs::FieldsProducer& fieldsProducer,
                        lucene::codecs::StoredFieldsReader& storedFields,
                        lucene::codecs::NormsProducer* normsProducer) {
  // SEGMENT line
  std::printf("SEGMENT %s maxDoc=%d codec=%s\n",
              segName.c_str(), maxDoc, codecName.c_str());

  // Collect sorted field names
  std::vector<std::string> names = sortedFieldNames(fieldInfos);

  // ---- Terms + Postings ----
  for (const auto& fieldName : names) {
    const FieldInfo* fi = fieldInfos.fieldInfo(fieldName);
    if (!fi) continue;
    if (fi->getIndexOptions() == IndexOptions::NONE) continue;

    std::printf("FIELD %s %s\n", segName.c_str(), fieldName.c_str());

    auto terms = fieldsProducer.terms(fieldName);
    if (!terms) continue;

    auto te = terms->iterator();
    if (!te) continue;

    bool hasPositions = (fi->getIndexOptions() >=
                         IndexOptions::DOCS_AND_FREQS_AND_POSITIONS);

    while (te->next() != nullptr) {
      const lucene::BytesRef* termRefPtr = te->term();
      if (!termRefPtr) break;
      const lucene::BytesRef& termRef = *termRefPtr;
      // Convert bytes to UTF-8 string
      std::string termText(reinterpret_cast<const char*>(termRef.bytes.data() + termRef.offset),
                           static_cast<size_t>(termRef.length));

      int docFreq = te->docFreq();
      std::printf("TERM %s %s %s docFreq=%d\n",
                  segName.c_str(), fieldName.c_str(), termText.c_str(), docFreq);

      // Get postings
      int flags = hasPositions
          ? (lucene::index::PostingsEnum::POSITIONS | lucene::index::PostingsEnum::FREQS)
          : lucene::index::PostingsEnum::FREQS;

      std::unique_ptr<lucene::index::PostingsEnum> pe =
          te->postings(nullptr, flags);
      if (!pe) continue;

      int docID;
      while ((docID = pe->nextDoc()) != NO_MORE_DOCS) {
        int freq = pe->freq();
        if (hasPositions) {
          std::string posList = "[";
          for (int i = 0; i < freq; i++) {
            if (i > 0) posList += ",";
            posList += std::to_string(pe->nextPosition());
          }
          posList += "]";
          std::printf("POSTING %s %s %s doc=%d freq=%d pos=%s\n",
                      segName.c_str(), fieldName.c_str(), termText.c_str(),
                      docID, freq, posList.c_str());
        } else {
          std::printf("POSTING %s %s %s doc=%d freq=%d pos=[]\n",
                      segName.c_str(), fieldName.c_str(), termText.c_str(),
                      docID, freq);
        }
      }
    }
  }

  // ---- Stored fields ----
  for (int docID = 0; docID < maxDoc; docID++) {
    CollectingVisitor v;
    storedFields.visitDocument(docID, v);

    // Sort by field name
    std::sort(v.fields.begin(), v.fields.end(),
              [](const CollectedField& a, const CollectedField& b) {
                return a.name < b.name;
              });

    for (const auto& f : v.fields) {
      switch (f.type) {
        case CollectedField::Type::STRING:
          std::printf("STORED %s %d %s STRING %s\n",
                      segName.c_str(), docID, f.name.c_str(), f.strValue.c_str());
          break;
        case CollectedField::Type::INT:
          std::printf("STORED %s %d %s INT %d\n",
                      segName.c_str(), docID, f.name.c_str(),
                      static_cast<int>(f.intValue));
          break;
        case CollectedField::Type::LONG:
          std::printf("STORED %s %d %s LONG %lld\n",
                      segName.c_str(), docID, f.name.c_str(),
                      static_cast<long long>(f.intValue));
          break;
        case CollectedField::Type::FLOAT:
          std::printf("STORED %s %d %s FLOAT %g\n",
                      segName.c_str(), docID, f.name.c_str(), f.floatValue);
          break;
        case CollectedField::Type::DOUBLE:
          std::printf("STORED %s %d %s DOUBLE %g\n",
                      segName.c_str(), docID, f.name.c_str(), f.doubleValue);
          break;
        case CollectedField::Type::BINARY:
          std::printf("STORED %s %d %s BINARY %s\n",
                      segName.c_str(), docID, f.name.c_str(),
                      hexEncode(f.binaryValue.data(), f.binaryValue.size()).c_str());
          break;
      }
    }
  }

  // ---- Norms ----
  if (normsProducer) {
    for (const auto& fieldName : names) {
      const FieldInfo* fi = fieldInfos.fieldInfo(fieldName);
      if (!fi) continue;
      if (fi->getIndexOptions() == IndexOptions::NONE) continue;
      if (fi->omitsNorms()) continue;

      std::shared_ptr<lucene::index::NumericDocValues> norms;
      try {
        norms = normsProducer->getNorms(*fi);
      } catch (...) {
        // Field has no norms
        continue;
      }
      if (!norms) continue;

      int docID;
      while ((docID = norms->nextDoc()) != NO_MORE_DOCS) {
        std::printf("NORM %s %s %d %lld\n",
                    segName.c_str(), fieldName.c_str(), docID,
                    static_cast<long long>(norms->longValue()));
      }
    }
  }
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

int main(int argc, char* argv[]) {
  if (argc < 2) {
    std::fprintf(stderr, "Usage: %s <index_dir>\n", argv[0]);
    return 1;
  }

  const std::string indexDir = argv[1];

  // ---------------------------------------------------------------------------
  // Codec registry: we know the fixture uses Lucene95 codec
  // ---------------------------------------------------------------------------
  auto lucene95 = std::make_shared<Lucene95Codec>();
  auto codecResolver = [&lucene95](const std::string& name) ->
      std::shared_ptr<lucene::codecs::Codec> {
    if (name == "Lucene95") return lucene95;
    // Unknown codec — return null; will cause errors later
    std::fprintf(stderr, "WARNING: unknown codec '%s'\n", name.c_str());
    return nullptr;
  };

  // ---------------------------------------------------------------------------
  // Open directory and read SegmentInfos
  // ---------------------------------------------------------------------------
  try {
    auto dir = std::make_shared<NIOFSDirectory>(fs::path(indexDir));
    auto sis = SegmentInfos::readLatestCommit(dir, codecResolver);

    // ---------------------------------------------------------------------------
    // Instantiate formats (all segments use same formats in Lucene95)
    // ---------------------------------------------------------------------------
    Lucene90FieldInfosFormat fiFormat;
    Lucene90NormsFormat normsFormat;

    // Stored fields: "Lucene90StoredFieldsFastData" (BEST_SPEED mode in Lucene95Codec),
    // no segment suffix, BEST_SPEED, chunkSize=16384, maxDocsPerChunk=128, blockShift=10
    Lucene90CompressingStoredFieldsFormat storedFieldsFormat(
        "Lucene90StoredFieldsFastData", "", CompressionMode::BEST_SPEED,
        16384, 128, 10);

    Lucene90PostingsFormat postingsFormat;

    // ---------------------------------------------------------------------------
    // Walk each segment
    // ---------------------------------------------------------------------------
    for (int i = 0; i < sis->size(); i++) {
      const auto& sci = sis->info(i);
      const auto& si = sci->info;
      const std::string segName = si->getName();
      const int maxDoc = si->maxDoc();
      const std::string codecName = si->getCodec()
          ? si->getCodec()->getName()
          : "unknown";

      // Read FieldInfos
      auto fieldInfosPtr = fiFormat.read(*dir, *si, "", IOContext::READ_CTX());
      const FieldInfos& fieldInfos = *fieldInfosPtr;

      // Open stored fields reader
      std::shared_ptr<lucene::codecs::StoredFieldsReader> sfReader;
      try {
        sfReader = storedFieldsFormat.fieldsReader(*dir, *si, fieldInfos,
                                                    IOContext::READ_CTX());
      } catch (const std::exception& e) {
        std::fprintf(stderr, "ERROR opening stored fields for %s: %s\n",
                     segName.c_str(), e.what());
        throw;
      }

      // Open norms producer
      std::shared_ptr<lucene::codecs::NormsProducer> normsProducer;
      if (fieldInfos.hasNorms()) {
        SegmentReadState normsState{dir, si, fieldInfosPtr, IOContext::READ_CTX()};
        try {
          normsProducer = normsFormat.normsProducer(normsState);
        } catch (const std::exception& e) {
          std::fprintf(stderr, "WARN: norms open failed for %s: %s\n",
                       segName.c_str(), e.what());
        }
      }

      // Open postings (PerFieldPostingsFormat uses suffix "Lucene90_0")
      const std::string postingsSuffix = "Lucene90_0";
      SegmentReadState postingsState{dir, si, fieldInfosPtr, IOContext::READ_CTX(),
                                     postingsSuffix};
      std::shared_ptr<lucene::codecs::FieldsProducer> fieldsProducer;
      try {
        fieldsProducer = postingsFormat.fieldsProducer(postingsState);
      } catch (const std::exception& e) {
        std::fprintf(stderr, "ERROR opening postings for %s: %s\n",
                     segName.c_str(), e.what());
        throw;
      }

      // Walk
      walkSegment(segName, maxDoc, codecName, fieldInfos,
                  *fieldsProducer, *sfReader, normsProducer.get());

      // Close
      fieldsProducer->close();
      sfReader->close();
      if (normsProducer) normsProducer->close();
    }

    dir->close();
  } catch (const std::exception& e) {
    std::fprintf(stderr, "ERROR: %s\n", e.what());
    // Print backtrace hint
    std::fprintf(stderr, "(check stderr for context)\n");
    return 1;
  }

  return 0;
}
