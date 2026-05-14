// Phase 9 Task 4 — Probe for latent bug #2.
//
// Reproduce the PHASE8_EXIT.md bug: with StandardAnalyzer (not
// WhitespaceAnalyzer) on a trivial 3-doc corpus, cpp-lusearch's
// terms() call returns null. Bug #1 (Task 3) must already be fixed
// before this probe is meaningful.
//
// Probe stays as a regression test post-fix.

#include "index/IndexWriter.hpp"
#include "index/IndexWriterConfig.hpp"
#include "analysis/standard/StandardAnalyzer.hpp"
#include "document/Document.hpp"
#include "document/StringField.hpp"
#include "document/TextField.hpp"
#include "store/NIOFSDirectory.hpp"

#include "DirectoryReader.hpp"
#include "LuceneTerms.hpp"

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <memory>

namespace fs = std::filesystem;
using namespace lucene::index;
using namespace lucene::document;
using namespace lucene::store;
using lucene::analysis::standard::StandardAnalyzer;

int main() {
    auto tmp = fs::temp_directory_path() / "phase9_sa_probe";
    fs::remove_all(tmp);
    fs::create_directories(tmp);

    {
        auto analyzer  = std::make_shared<StandardAnalyzer>();
        auto config    = std::make_shared<IndexWriterConfig>(analyzer);
        config->setOpenMode(OpenMode::CREATE);
        auto directory = std::make_shared<NIOFSDirectory>(tmp.string());
        IndexWriter writer(directory, config);

        for (const auto& body : { "hello world",
                                  "lucene quick fox",
                                  "quick brown fox jumps" }) {
            Document doc;
            doc.add(std::make_shared<StringField>("path", "p", true));
            doc.add(std::make_shared<TextField>  ("contents", body, false));
            writer.addDocument(doc);
        }
        writer.commit();
        writer.close();
    }

    auto reader = cpplusearch::DirectoryReader::open(tmp.string());
    if (!reader || reader->numDocs() != 3) {
        std::fprintf(stderr, "FAIL: read-back broken (numDocs=%d)\n",
                     reader ? reader->numDocs() : -1);
        return 1;
    }
    auto seg   = reader->leaves()[0];
    auto terms = seg->terms("contents");
    if (!terms) {
        std::fprintf(stderr, "FAIL: terms(\"contents\") returned nullptr "
                             "after StandardAnalyzer indexing -- bug #2 reproduced\n");
        return 1;
    }
    std::printf("PASS: terms(\"contents\") returned non-null -- bug #2 fixed\n");
    return 0;
}
