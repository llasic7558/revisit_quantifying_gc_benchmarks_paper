// benchmarks/c-lusearch/LuceneSearcher.java
import org.apache.lucene.analysis.standard.StandardAnalyzer;
import org.apache.lucene.document.*;
import org.apache.lucene.index.*;
import org.apache.lucene.search.*;
import org.apache.lucene.search.similarities.BM25Similarity;
import org.apache.lucene.store.FSDirectory;

import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.regex.Pattern;

/**
 * Indexes DaCapo linedoc input with Lucene, then searches using BM25
 * with the same query files used by c-lusearch.
 *
 * Multiple linedoc files are passed as one platform-path-separated argument.
 *
 * Usage: java -cp .:lib/* LuceneSearcher <linedoc-files> <query-dir> <num-query-sets> <output-tsv> [top-n] [stats-json]
 */
public class LuceneSearcher {

    public static void main(String[] args) throws Exception {
        if (args.length < 4) {
            System.err.println("Usage: java LuceneSearcher <linedoc-files> <query-dir> <num-query-sets> <output-tsv> [top-n] [stats-json]");
            System.exit(1);
        }

        List<String> inputFiles = Arrays.asList(
            args[0].split(Pattern.quote(File.pathSeparator), -1)
        );
        String queryDir = args[1];
        int numQuerySets = Integer.parseInt(args[2]);
        String outputTsv = args[3];
        int topN = args.length > 4 ? Integer.parseInt(args[4]) : 10;
        String statsJson = args.length > 5 ? args[5] : null;

        Path indexDir = Files.createTempDirectory("lucene-search-idx-");

        // Workload counters
        long documentsScored = 0;
        long resultsCollected = 0;
        long totalAllocs = 0;
        long totalAllocBytes = 0;

        // Phase 1: Index documents (same as LuceneTermDumper)
        System.out.println("Indexing: " + String.join(", ", inputFiles));
        int docCount;
        try (StandardAnalyzer analyzer = new StandardAnalyzer();
             FSDirectory dir = FSDirectory.open(indexDir)) {

            IndexWriterConfig config = new IndexWriterConfig(analyzer);
            config.setOpenMode(IndexWriterConfig.OpenMode.CREATE);
            config.setMergePolicy(new LogByteSizeMergePolicy());

            try (IndexWriter writer = new IndexWriter(dir, config)) {
                docCount = 0;
                for (String inputFile : inputFiles) {
                    try (BufferedReader reader = new BufferedReader(new FileReader(inputFile))) {
                        String line;
                        while ((line = reader.readLine()) != null) {
                            String[] parts = line.split("\t", 3);
                            if (parts.length < 3) continue;

                            Document doc = new Document();

                            FieldType contentsType = new FieldType();
                            contentsType.setStored(false);
                            contentsType.setIndexOptions(IndexOptions.DOCS_AND_FREQS);
                            contentsType.setTokenized(true);
                            contentsType.freeze();
                            doc.add(new Field("contents", parts[2], contentsType));

                            doc.add(new StoredField("doc_id", docCount));

                            // Allocation tracking: Document + FieldType + 2 Fields per doc
                            totalAllocs += 4;
                            totalAllocBytes += 4 * 80;

                            writer.addDocument(doc);
                            docCount++;
                        }
                    }
                }
                System.out.println("Indexed " + docCount + " documents");
                writer.forceMerge(1);
            }
        }

        // Phase 2: Search
        System.out.println("Searching with BM25 (k1=1.2, b=0.75)...");
        int totalQueries = 0;
        try (FSDirectory dir = FSDirectory.open(indexDir);
             DirectoryReader reader = DirectoryReader.open(dir);
             PrintWriter out = new PrintWriter(new FileWriter(outputTsv))) {

            IndexSearcher searcher = new IndexSearcher(reader);
            searcher.setSimilarity(new BM25Similarity(1.2f, 0.75f));

            out.println("query_file\tterm\trank\tdoc_id\tscore");

            for (int qset = 0; qset < numQuerySets; qset++) {
                String qfile = String.format("query%04d.txt", qset);
                Path qpath = Paths.get(queryDir, qfile);
                if (!Files.exists(qpath)) {
                    System.err.println("Warning: query file not found: " + qpath);
                    continue;
                }

                List<String> terms = Files.readAllLines(qpath);
                for (String term : terms) {
                    term = term.trim();
                    if (term.isEmpty()) continue;

                    TermQuery tq = new TermQuery(new Term("contents", term.toLowerCase()));
                    TopDocs topDocs = searcher.search(tq, topN);

                    // Track: TermQuery + Term + TopDocs per query
                    totalAllocs += 3;
                    totalAllocBytes += 3 * 60;

                    documentsScored += topDocs.totalHits.value;

                    if (topDocs.scoreDocs.length == 0) {
                        out.println(qfile + "\t" + term + "\t0\t\t");
                    } else {
                        for (int i = 0; i < topDocs.scoreDocs.length; i++) {
                            ScoreDoc sd = topDocs.scoreDocs[i];
                            Document hitDoc = searcher.storedFields().document(sd.doc);
                            int docId = hitDoc.getField("doc_id").numericValue().intValue();
                            out.printf("%s\t%s\t%d\t%d\t%.6f%n",
                                qfile, term, i + 1, docId, sd.score);
                            resultsCollected++;
                            // Track: ScoreDoc + Document per result
                            totalAllocs += 2;
                            totalAllocBytes += 2 * 60;
                        }
                    }
                    totalQueries++;
                }
            }
            System.out.println("Searched " + totalQueries + " queries -> " + outputTsv);
        }

        // Write workload stats JSON
        if (statsJson != null) {
            try (PrintWriter sw = new PrintWriter(new FileWriter(statsJson))) {
                sw.println("{");
                sw.println("  \"benchmark\": \"lusearch\",");
                sw.println("  \"language\": \"java\",");
                sw.println("  \"counters\": {");
                sw.printf("    \"queries_executed\": %d,%n", totalQueries);
                sw.printf("    \"terms_looked_up\": %d,%n", totalQueries);
                sw.printf("    \"documents_scored\": %d,%n", documentsScored);
                sw.printf("    \"results_collected\": %d%n", resultsCollected);
                sw.println("  },");
                sw.println("  \"allocation\": {");
                sw.printf("    \"total_allocs\": %d,%n", totalAllocs);
                sw.printf("    \"total_bytes\": %d,%n", totalAllocBytes);
                sw.printf("    \"total_frees\": 0%n");
                sw.println("  }");
                sw.println("}");
            }
            System.out.println("Workload stats -> " + statsJson);
        }

        // Cleanup
        for (File f : indexDir.toFile().listFiles()) f.delete();
        indexDir.toFile().delete();
    }
}
