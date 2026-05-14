// Phase 9 Task 3 — Probe for latent bug #1.
//
// Reproduce the PHASE8_EXIT.md bug: TextField stored=false on a tiny
// 3-doc corpus produces an index where cpp-lusearch's seg->terms("contents")
// returns nullptr.
//
// Bypasses cpp-luindex/Luindex.cpp so this probe stays valid regardless
// of Luindex.cpp's hardcoded field config (which Task 5 will revert
// from the Phase 8 workaround). Uses WhitespaceAnalyzer to isolate
// from latent bug #2.

#include "index/IndexWriter.hpp"
#include "index/IndexWriterConfig.hpp"
#include "analysis/WhitespaceAnalyzer.hpp"
#include "document/Document.hpp"
#include "document/StringField.hpp"
#include "document/TextField.hpp"
#include "document/StoredField.hpp"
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

int main() {
    auto tmp = fs::temp_directory_path() / "phase9_t3_probe";
    fs::remove_all(tmp);
    fs::create_directories(tmp);

    {
        auto analyzer  = std::make_shared<lucene::analysis::WhitespaceAnalyzer>();
        auto config    = std::make_shared<IndexWriterConfig>(analyzer);
        config->setOpenMode(OpenMode::CREATE);
        auto directory = std::make_shared<NIOFSDirectory>(tmp.string());
        IndexWriter writer(directory, config);

        // Mirror cpp-luindex/Luindex.cpp's exact field schema: path
        // (StringField stored), contents (TextField stored=false — bug
        // surface), modified (StoredField). Use the same 8-doc tiny_corpus
        // shape so we exercise the same DefaultIndexingChain code path.
        const char* corpus[][3] = {
            {"1", "1601", "To be or not to be that is the question"},
            {"2", "1606", "Out out brief candle life is a tale told by an idiot"},
            {"3", "1597", "But soft what light through yonder window breaks"},
        };
        for (const auto& row : corpus) {
            Document doc;
            doc.add(std::make_shared<StringField>("path", row[0], /*stored=*/true));
            // KEY: stored=false on TextField — this is the bug surface.
            doc.add(std::make_shared<TextField>  ("contents", row[2], /*stored=*/false));
            doc.add(std::make_shared<StoredField>("modified", row[1]));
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
        std::fprintf(stderr, "FAIL: terms(\"contents\") returned nullptr -- bug #1 reproduced\n");
        return 1;
    }
    std::printf("PASS: terms(\"contents\") returned non-null -- bug #1 fixed\n");
    return 0;
}
