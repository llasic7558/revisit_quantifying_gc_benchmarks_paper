#include "alloc_track.hpp"
#include "bench_driver.hpp"
#include "mallinfo_check.hpp"
#include "IndexReader.hpp"
#include "IndexSearcher.hpp"
#include "QueryLoader.hpp"
#include "QueryParser.hpp"
#include "DirectoryReader.hpp"
#ifdef CPP_LUSEARCH_LEGACY_FORMAT
#include "SegmentReader.hpp"
#include "SimplifiedInvIndex.hpp"
#endif
#include "BM25Similarity.hpp"
#include "ScoreDoc.hpp"
#include "TopDocs.hpp"
#include <cstdio>
#include <cstring>
#include <memory>
#include <pthread.h>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <vector>
#include <optional>
#include <utility>

// Phase \xce\xb4: threaded search with TSV output matching c-lusearch's golden format.
//   - Each thread writes to <output_dir>/lusearch.out<thread_id>
//   - Format per row: query_file\tterm\trank\tdoc_id\tscore
//   - Zero-hit rows: query_file\tterm\t0\t\t
//   - topN defaults to 10 (c-lusearch default)
//
// After all threads finish, main prints an aggregate summary.

namespace {

constexpr int DEFAULT_TOP_N = 10;

struct ThreadResult {
    int64_t queries_parsed    = 0;
    int64_t nonempty_queries  = 0;
    int64_t docs_collected    = 0;
    double  sum_score         = 0.0;
    float   max_score         = 0.0f;
    std::string error;
};

struct ThreadCtx {
    cpplusearch::IndexSearcher*               searcher;
    std::shared_ptr<cpplusearch::IndexReader> reader;
    const std::vector<cpplusearch::QuerySet>* sets;
    int                                       start;
    int                                       count;
    int                                       thread_id;
    int                                       top_n;
    bool                                      key_by_path = false;
    std::string                               output_file;
    std::string                               search_field;
    ThreadResult                              result;
};

void write_tsv_row(FILE* f, const std::string& query_file, const std::string& term,
                   int rank, int doc_id, float score) {
    if (rank == 0) {
        // Zero-hit row — empty doc_id and score columns.
        std::fprintf(f, "%s\t%s\t0\t\t\n", query_file.c_str(), term.c_str());
    } else {
        std::fprintf(f, "%s\t%s\t%d\t%d\t%.6f\n",
                     query_file.c_str(), term.c_str(),
                     rank, doc_id, static_cast<double>(score));
    }
}

// --key-by-path overload: project the stored "path" string in column 4
// instead of the internal docID. Phase 9's four-way equivalence harness
// relies on this so cpp-built and Java-built indexes (whose docIDs differ)
// can be diffed by canonical document key.
void write_tsv_row_path(FILE* f, const std::string& query_file, const std::string& term,
                        int rank, const std::string& path, float score) {
    if (rank == 0) {
        // Zero-hit row — identical to the docID variant (last two columns empty).
        std::fprintf(f, "%s\t%s\t0\t\t\n", query_file.c_str(), term.c_str());
    } else {
        std::fprintf(f, "%s\t%s\t%d\t%s\t%.6f\n",
                     query_file.c_str(), term.c_str(),
                     rank, path.c_str(), static_cast<double>(score));
    }
}

// RAII wrapper for FILE*: closes automatically on scope exit. Needed so that
// exceptions inside search_worker don't leak the per-thread output file.
struct FileGuard {
    FILE* f;
    explicit FileGuard(FILE* file) : f(file) {}
    ~FileGuard() { if (f) std::fclose(f); }
    FileGuard(const FileGuard&) = delete;
    FileGuard& operator=(const FileGuard&) = delete;
};

void* search_worker(void* arg) {
    auto* ctx = static_cast<ThreadCtx*>(arg);

    FILE* out_raw = std::fopen(ctx->output_file.c_str(), "w");
    if (!out_raw) {
        ctx->result.error = "thread " + std::to_string(ctx->thread_id) +
            ": cannot open " + ctx->output_file + ": " +
            std::strerror(errno);
        return nullptr;
    }
    FileGuard out_guard(out_raw);  // closes on scope exit, even on exception
    FILE* out = out_guard.f;

    try {
        cpplusearch::QueryParser parser(ctx->search_field);

        for (int i = 0; i < ctx->count; i++) {
            const auto& qs = (*ctx->sets)[static_cast<size_t>(ctx->start + i)];
            for (const auto& original_term : qs.lines) {
                ctx->result.queries_parsed++;

                auto q = parser.parse(original_term);
                if (!q) continue;
                ctx->result.nonempty_queries++;

                lucene::TopDocs td = ctx->searcher->search(q, ctx->top_n);

                for (const auto& sd : td.scoreDocs) {
                    ctx->result.docs_collected++;
                    ctx->result.sum_score += sd.score;
                    if (sd.score > ctx->result.max_score) ctx->result.max_score = sd.score;
                }

                if (td.scoreDocs.empty()) {
                    if (ctx->key_by_path) {
                        write_tsv_row_path(out, qs.filename, original_term, 0, std::string(), 0.0f);
                    } else {
                        write_tsv_row(out, qs.filename, original_term, 0, 0, 0.0f);
                    }
                } else {
                    for (size_t r = 0; r < td.scoreDocs.size(); r++) {
                        const int doc_id = td.scoreDocs[r].doc;
                        const int rank   = static_cast<int>(r + 1);
                        if (ctx->key_by_path) {
                            std::string path;
                            auto pathOpt = ctx->reader
                                ? ctx->reader->storedField(doc_id, "path")
                                : std::nullopt;
                            if (pathOpt.has_value()) {
                                path = std::move(*pathOpt);
                            } else {
                                // Defensive fallback: never silently drop a hit.
                                path = std::to_string(doc_id);
                            }
                            write_tsv_row_path(out, qs.filename, original_term,
                                               rank, path, td.scoreDocs[r].score);
                        } else {
                            write_tsv_row(out, qs.filename, original_term,
                                          rank, doc_id, td.scoreDocs[r].score);
                        }
                    }
                }
            }
        }
    } catch (const std::exception& e) {
        ctx->result.error = "thread " + std::to_string(ctx->thread_id) +
            ": " + e.what();
    } catch (...) {
        ctx->result.error = "thread " + std::to_string(ctx->thread_id) +
            ": unknown exception";
    }
    return nullptr;
}

const char* preset_to_path(const char* size) {
    if (!std::strcmp(size, "small"))   return "../c-luindex/index";
    if (!std::strcmp(size, "default")) return "../c-luindex/index-default";
    if (!std::strcmp(size, "large"))   return "../c-luindex/index-large";
    return nullptr;
}

int preset_num_sets(const char* size) {
    if (!std::strcmp(size, "small"))   return 8;
    if (!std::strcmp(size, "default")) return 2048;
    if (!std::strcmp(size, "large"))   return 2048;
    return 0;
}

}  // anonymous namespace

int main(int argc, char** argv) {
    const char* size_name = nullptr;
    const char* query_dir_arg = nullptr;
    const char* field_arg = nullptr;
    int         num_sets_arg = 0;
    int         top_n = DEFAULT_TOP_N;
    bool        key_by_path = false;

    std::vector<char*> passthrough;
    passthrough.push_back(argv[0]);
    for (int i = 1; i < argc; i++) {
        if (!std::strcmp(argv[i], "-s") && i + 1 < argc) {
            size_name = argv[++i];
            passthrough.push_back(const_cast<char*>("-s"));
            passthrough.push_back(argv[i]);
        } else if (!std::strcmp(argv[i], "--queries") && i + 1 < argc) {
            query_dir_arg = argv[++i];
        } else if (!std::strcmp(argv[i], "--field") && i + 1 < argc) {
            field_arg = argv[++i];
        } else if (!std::strcmp(argv[i], "-q") && i + 1 < argc) {
            num_sets_arg = std::atoi(argv[++i]);
        } else if (!std::strcmp(argv[i], "--top") && i + 1 < argc) {
            top_n = std::atoi(argv[++i]);
            if (top_n < 1) top_n = DEFAULT_TOP_N;
        } else if (!std::strcmp(argv[i], "--key-by-path")) {
            key_by_path = true;
        } else {
            passthrough.push_back(argv[i]);
        }
    }

    bench::Args args;
    int rc = bench::parse_args(
        static_cast<int>(passthrough.size()),
        passthrough.data(),
        args, preset_to_path, "scratch");
    if (rc != 0) return rc;

    track_allocs = args.alloc_stats ? 1 : 0;

    const char* query_dir = query_dir_arg
        ? query_dir_arg
        : "../c-lusearch/data/queries";

    // Default search field: "body" for c-luindex SimplifiedInvIndex indexes;
    // pass --field contents for Lucene/DaCapo indexes.
    std::string search_field = field_arg ? field_arg : "body";

    int num_sets = num_sets_arg;
    if (num_sets <= 0 && size_name) num_sets = preset_num_sets(size_name);
    if (num_sets <= 0) {
        std::fprintf(stderr, "cpp-lusearch: need either -s <size> or -q <N>.\n");
        return 1;
    }

    // Ensure output directory exists.
    std::string output_dir = args.output ? args.output : "scratch";
    mkdir(output_dir.c_str(), 0755);

    std::fprintf(stderr, "cpp-lusearch Phase \xce\xb4: loading index from %s\n", args.input);
#ifdef CPP_LUSEARCH_LEGACY_FORMAT
    // Legacy SimplifiedInvIndex path — retired in Phase 3 Task 13.
    std::shared_ptr<cpplusearch::SimplifiedInvIndex> idx;
    try {
        idx = cpplusearch::SimplifiedInvIndex::load(args.input);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "  ERROR: %s\n", e.what());
        return 1;
    }
    std::fprintf(stderr,
        "  num_terms=%d num_docs=%d sumTTF=%lld avgDocLength=%.2f\n",
        idx->numTerms(), idx->numDocs(),
        static_cast<long long>(idx->sumTotalTermFreq()),
        static_cast<double>(idx->avgDocLength()));

    auto reader = std::make_shared<cpplusearch::SegmentReader>(idx);
    cpplusearch::IndexSearcher searcher(reader);
#else
    // Phase 3: Lucene-native via DirectoryReader.
    std::shared_ptr<cpplusearch::DirectoryReader> reader;
    try {
        reader = cpplusearch::DirectoryReader::open(args.input);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "  ERROR: %s\n", e.what());
        return 1;
    }
    cpplusearch::IndexSearcher searcher(reader);
#endif
    searcher.setSimilarity(std::make_shared<lucene::BM25Similarity>());

    std::fprintf(stderr, "cpp-lusearch Phase \xce\xb4: loading %d query sets from %s\n",
                 num_sets, query_dir);
    std::vector<cpplusearch::QuerySet> sets;
    try {
        sets = cpplusearch::loadQuerySets(query_dir, num_sets);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "  ERROR: %s\n", e.what());
        return 1;
    }
    std::fprintf(stderr, "  loaded %zu query sets (top-N=%d)\n", sets.size(), top_n);

    int total_sets = static_cast<int>(sets.size());
    int num_threads = args.threads > 0 ? args.threads : 1;
    if (num_threads > total_sets) num_threads = total_sets;

    if (key_by_path && num_threads > 1) {
        std::fprintf(stderr,
            "cpp-lusearch: --key-by-path requires single-threaded mode (-t 1) "
            "because the stored-fields reader is not thread-safe.\n");
        return 1;
    }

    std::fprintf(stderr,
        "cpp-lusearch Phase \xce\xb4: running %d thread(s) over %d query set(s) -> %s/\n",
        num_threads, total_sets, output_dir.c_str());

    std::vector<ThreadCtx> ctxs(static_cast<size_t>(num_threads));
    int per = total_sets / num_threads;
    int rem = total_sets % num_threads;
    int offset = 0;
    for (int t = 0; t < num_threads; t++) {
        auto& c = ctxs[static_cast<size_t>(t)];
        c.searcher     = &searcher;
        c.reader       = reader;
        c.sets         = &sets;
        c.start        = offset;
        c.count        = per + (t < rem ? 1 : 0);
        c.thread_id    = t;
        c.top_n        = top_n;
        c.key_by_path  = key_by_path;
        c.output_file  = output_dir + "/lusearch.out" + std::to_string(t);
        c.search_field = search_field;
        offset += c.count;
    }

    if (num_threads == 1) {
        search_worker(&ctxs[0]);
    } else {
        std::vector<pthread_t> tids(static_cast<size_t>(num_threads));
        for (int t = 0; t < num_threads; t++) {
            if (pthread_create(&tids[static_cast<size_t>(t)], nullptr,
                               search_worker, &ctxs[static_cast<size_t>(t)]) != 0) {
                std::fprintf(stderr, "ERROR: pthread_create failed for thread %d\n", t);
                for (int prior = 0; prior < t; prior++) {
                    pthread_join(tids[static_cast<size_t>(prior)], nullptr);
                }
                return 1;
            }
        }
        for (int t = 0; t < num_threads; t++) {
            pthread_join(tids[static_cast<size_t>(t)], nullptr);
        }
    }

    for (const auto& c : ctxs) {
        if (!c.result.error.empty()) {
            std::fprintf(stderr, "ERROR: %s\n", c.result.error.c_str());
            return 1;
        }
    }

    ThreadResult total;
    for (const auto& c : ctxs) {
        total.queries_parsed    += c.result.queries_parsed;
        total.nonempty_queries  += c.result.nonempty_queries;
        total.docs_collected    += c.result.docs_collected;
        total.sum_score         += c.result.sum_score;
        if (c.result.max_score > total.max_score) total.max_score = c.result.max_score;
    }

    double avg = total.docs_collected > 0
                 ? total.sum_score / static_cast<double>(total.docs_collected)
                 : 0.0;

    std::fprintf(stderr,
        "\ncpp-lusearch Phase \xce\xb4: summary\n"
        "  queries_parsed   = %lld\n"
        "  nonempty_queries = %lld\n"
        "  docs_collected   = %lld\n"
        "  avg_score        = %.4f\n"
        "  max_score        = %.4f\n"
        "cpp-lusearch Phase \xce\xb4: wrote per-thread TSV to %s/lusearch.out*\n",
        static_cast<long long>(total.queries_parsed),
        static_cast<long long>(total.nonempty_queries),
        static_cast<long long>(total.docs_collected),
        avg, static_cast<double>(total.max_score),
        output_dir.c_str());

    if (args.alloc_stats) {
        print_alloc_stats(stderr);
        print_t1_t3_agreement(stderr);
    }
    return 0;
}
