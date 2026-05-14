// cpp-luindex/java_reference/DumpTopDocs.java
//
// Phase 9 reference searcher. Open any Lucene 9.7.0 index, run a list
// of single-term queries against the "contents" field, and emit a TSV
// keyed by canonical doc identifier (the stored "path" field).
//
// Output format (matches cpp-lusearch's lusearch.out0 conventions):
//   <term> \t <rank> \t <path> \t <score>
// One zero-hit row per term-with-no-results, formatted as:
//   <term> \t 0 \t \t
//
// Usage:
//   java -cp out:<lucene jars> DumpTopDocs <index-dir> <queries-file> <output-tsv>

import java.io.BufferedReader;
import java.io.PrintWriter;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;

import org.apache.lucene.analysis.standard.StandardAnalyzer;
import org.apache.lucene.document.Document;
import org.apache.lucene.index.DirectoryReader;
import org.apache.lucene.queryparser.classic.QueryParser;
import org.apache.lucene.search.IndexSearcher;
import org.apache.lucene.search.Query;
import org.apache.lucene.search.ScoreDoc;
import org.apache.lucene.search.TopDocs;
import org.apache.lucene.search.similarities.BM25Similarity;
import org.apache.lucene.store.FSDirectory;

public class DumpTopDocs {

    private static final int TOP_K = 10;

    public static void main(String[] args) throws Exception {
        if (args.length != 3) {
            System.err.println("Usage: DumpTopDocs <index-dir> <queries-file> <output-tsv>");
            System.exit(2);
        }

        Path indexDir    = Paths.get(args[0]);
        Path queriesPath = Paths.get(args[1]);
        Path outPath     = Paths.get(args[2]);

        try (FSDirectory dir         = FSDirectory.open(indexDir);
             DirectoryReader reader  = DirectoryReader.open(dir);
             StandardAnalyzer analyzer = new StandardAnalyzer();
             PrintWriter pw          = new PrintWriter(outPath.toFile(), StandardCharsets.UTF_8)) {

            IndexSearcher searcher = new IndexSearcher(reader);
            searcher.setSimilarity(new BM25Similarity());
            QueryParser parser = new QueryParser("contents", analyzer);

            try (BufferedReader br = Files.newBufferedReader(queriesPath, StandardCharsets.UTF_8)) {
                String line;
                while ((line = br.readLine()) != null) {
                    String term = line.trim();
                    if (term.isEmpty()) continue;
                    Query q = parser.parse(QueryParser.escape(term));
                    TopDocs td = searcher.search(q, TOP_K);
                    if (td.scoreDocs.length == 0) {
                        pw.printf("%s\t%d\t%s\t%s%n", term, 0, "", "");
                        continue;
                    }
                    int rank = 1;
                    for (ScoreDoc sd : td.scoreDocs) {
                        Document d = searcher.storedFields().document(sd.doc);
                        String path = d.get("path");
                        if (path == null) path = "";
                        pw.printf("%s\t%d\t%s\t%.6f%n", term, rank++, path, sd.score);
                    }
                }
            }
        }
    }
}
