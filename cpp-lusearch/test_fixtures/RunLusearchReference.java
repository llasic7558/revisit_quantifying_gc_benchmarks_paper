// cpp-lusearch/test_fixtures/RunLusearchReference.java
//
// Java reference searcher for the dacapo_small fixture.
//
// Searches a Lucene index using BM25 (k1=1.2, b=0.75) and emits results in
// the same TSV format used by cpp-lusearch main.cpp and c-lusearch's golden:
//
//   query_file  term  rank  doc_id  score
//
// where doc_id is the Lucene internal (leaf-level) integer doc ID, rank is
// 1-based (0 for zero-hit queries), and the zero-hit row has empty doc_id/score.
//
// Usage — two modes:
//
//   (a) Single flat file (legacy):
//       java -cp <lucene-jars>:. RunLusearchReference \
//            <index-dir> <queries-file> [topN]
//
//       <queries-file> : flat text, one term per line.
//       The query_file column is set to the basename of this file.
//
//   (b) Directory of per-set files (Phase 3 gate mode):
//       java -cp <lucene-jars>:. RunLusearchReference \
//            <index-dir> <queries-dir> [topN]
//
//       <queries-dir> : directory containing query*.txt files (sorted).
//       The query_file column is set to the basename of each file.
//
// Requires lucene-core-*.jar and lucene-backward-codecs-*.jar on the
// classpath so that pre-9.7 codec segments (e.g. Lucene94) can be read.

import java.io.*;
import java.nio.file.*;
import java.nio.file.attribute.BasicFileAttributes;
import java.util.*;
import java.util.stream.*;
import org.apache.lucene.index.*;
import org.apache.lucene.search.*;
import org.apache.lucene.search.similarities.BM25Similarity;
import org.apache.lucene.store.FSDirectory;

public class RunLusearchReference {

    // Search field — must match whatever field the index was built with.
    // DaCapo's pre-built lusearch index uses "contents".
    private static final String FIELD = "contents";

    public static void main(String[] argv) throws Exception {
        if (argv.length < 2) {
            System.err.println(
                "usage: RunLusearchReference <index-dir> <queries-file-or-dir> [topN]");
            System.exit(2);
        }
        Path indexDir  = Paths.get(argv[0]);
        Path qPath     = Paths.get(argv[1]);
        int  topN      = argv.length > 2 ? Integer.parseInt(argv[2]) : 10;

        FSDirectory dir    = FSDirectory.open(indexDir);
        DirectoryReader reader = DirectoryReader.open(dir);
        IndexSearcher searcher = new IndexSearcher(reader);
        searcher.setSimilarity(new BM25Similarity(1.2f, 0.75f));

        // Header matches c-lusearch golden format.
        PrintWriter out = new PrintWriter(
            new BufferedWriter(new OutputStreamWriter(System.out)));
        out.println("query_file\tterm\trank\tdoc_id\tscore");

        if (Files.isDirectory(qPath)) {
            // Directory mode: enumerate query*.txt files sorted by name.
            List<Path> queryFiles = Files.list(qPath)
                .filter(p -> {
                    String n = p.getFileName().toString();
                    return n.startsWith("query") && n.endsWith(".txt") && n.length() >= 10;
                })
                .sorted(Comparator.comparing(p -> p.getFileName().toString()))
                .collect(Collectors.toList());
            for (Path qf : queryFiles) {
                runQueriesFromFile(searcher, qf, topN, out);
            }
        } else {
            // Single-file mode (legacy).
            runQueriesFromFile(searcher, qPath, topN, out);
        }

        out.flush();
        reader.close();
        dir.close();
    }

    private static void runQueriesFromFile(
            IndexSearcher searcher, Path qFile, int topN, PrintWriter out)
            throws Exception {
        String qfileName = qFile.getFileName().toString();
        try (BufferedReader br = Files.newBufferedReader(qFile)) {
            String rawLine;
            while ((rawLine = br.readLine()) != null) {
                String line = rawLine.trim();
                if (line.isEmpty() || line.startsWith("#")) continue;

                // Match DaCapo/c-lusearch behaviour: lowercase the term before lookup.
                String termText = line.toLowerCase(java.util.Locale.ROOT);
                TermQuery tq = new TermQuery(new Term(FIELD, termText));
                TopDocs td = searcher.search(tq, topN);

                if (td.scoreDocs.length == 0) {
                    // Zero-hit row: rank=0, empty doc_id and score columns.
                    out.printf("%s\t%s\t0\t\t%n", qfileName, line);
                } else {
                    for (int i = 0; i < td.scoreDocs.length; i++) {
                        ScoreDoc sd = td.scoreDocs[i];
                        out.printf("%s\t%s\t%d\t%d\t%.6f%n",
                            qfileName, line, i + 1, sd.doc, sd.score);
                    }
                }
            }
        }
    }
}
