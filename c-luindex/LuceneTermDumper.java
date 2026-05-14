import org.apache.lucene.analysis.standard.StandardAnalyzer;
import org.apache.lucene.document.*;
import org.apache.lucene.index.*;
import org.apache.lucene.store.FSDirectory;

import java.io.*;
import java.nio.file.*;

/**
 * Indexes the same DaCapo luindex line-doc input using Lucene's StandardAnalyzer,
 * then dumps all terms with doc_count and total_freq for comparison against
 * the C luindex implementation.
 *
 * Usage: java -cp .:lib/* LuceneTermDumper <linedoc-file> <output-tsv> [stats-json]
 */
public class LuceneTermDumper {

    public static void main(String[] args) throws Exception {
        if (args.length < 2) {
            System.err.println("Usage: java -cp .:lib/* LuceneTermDumper <linedoc-file> <output-tsv> [stats-json]");
            System.exit(1);
        }

        String inputFile = args[0];
        String outputTsv = args[1];
        String statsJson = args.length > 2 ? args[2] : null;
        Path indexDir = Files.createTempDirectory("lucene-term-dump-");

        System.out.println("Indexing: " + inputFile);

        // Workload counters
        long inputBytesRead = 0;
        long totalAllocs = 0;
        long totalAllocBytes = 0;

        // Phase 1: Index the documents exactly as DaCapo luindex does
        int docCount;
        try (StandardAnalyzer analyzer = new StandardAnalyzer();
             FSDirectory dir = FSDirectory.open(indexDir)) {

            IndexWriterConfig config = new IndexWriterConfig(analyzer);
            config.setOpenMode(IndexWriterConfig.OpenMode.CREATE);
            config.setMergePolicy(new LogByteSizeMergePolicy());

            try (IndexWriter writer = new IndexWriter(dir, config)) {
                docCount = 0;
                try (BufferedReader reader = new BufferedReader(new FileReader(inputFile))) {
                    String line;
                    while ((line = reader.readLine()) != null) {
                        inputBytesRead += line.length() + 1; // +1 for newline
                        String[] parts = line.split("\t", 3);
                        if (parts.length < 3) continue;

                        Document doc = new Document();
                        // 3 FieldType + 3 Field + 1 Document per doc
                        totalAllocs += 7;
                        totalAllocBytes += 7 * 80; // ~80 bytes avg per Lucene object

                        FieldType titleType = new FieldType();
                        titleType.setStored(true);
                        titleType.setIndexOptions(IndexOptions.DOCS);
                        titleType.setTokenized(false);
                        titleType.freeze();
                        doc.add(new Field("title", parts[0], titleType));

                        FieldType modType = new FieldType();
                        modType.setStored(true);
                        modType.setIndexOptions(IndexOptions.DOCS);
                        modType.setTokenized(false);
                        modType.freeze();
                        doc.add(new Field("modified", parts[1], modType));

                        FieldType contentsType = new FieldType();
                        contentsType.setStored(false);
                        contentsType.setIndexOptions(IndexOptions.DOCS_AND_FREQS);
                        contentsType.setTokenized(true);
                        contentsType.freeze();
                        doc.add(new Field("contents", parts[2], contentsType));

                        writer.addDocument(doc);
                        docCount++;
                        if (docCount % 100 == 0)
                            System.out.println("  " + docCount + " documents indexed...");
                    }
                }

                System.out.println("Indexing complete: " + docCount + " documents");
                System.out.println("Force merging...");
                writer.forceMerge(1);
            }
        }

        // Phase 2: Read the index and dump terms for the "contents" field
        System.out.println("Reading index and dumping terms...");
        int totalTerms = 0;
        long tokensGenerated = 0;
        long postingEntries = 0;

        try (FSDirectory dir = FSDirectory.open(indexDir);
             DirectoryReader reader = DirectoryReader.open(dir);
             PrintWriter out = new PrintWriter(new FileWriter(outputTsv))) {

            out.println("term\tdoc_count\ttotal_freq");

            for (LeafReaderContext ctx : reader.leaves()) {
                LeafReader leaf = ctx.reader();
                Terms terms = leaf.terms("contents");
                if (terms == null) continue;

                tokensGenerated = terms.getSumTotalTermFreq();

                TermsEnum termsEnum = terms.iterator();
                while (termsEnum.next() != null) {
                    String term = termsEnum.term().utf8ToString();
                    int docFreq = termsEnum.docFreq();
                    long totalTermFreq = termsEnum.totalTermFreq();
                    out.println(term + "\t" + docFreq + "\t" + totalTermFreq);
                    totalTerms++;
                    postingEntries += docFreq;
                }
            }

            System.out.println("Dumped " + totalTerms + " terms -> " + outputTsv);
        }

        // Estimate additional allocations from Lucene internals
        // Each term generates: Term object + BytesRef + String
        totalAllocs += totalTerms * 3L;
        totalAllocBytes += totalTerms * 120L; // ~120 bytes per term object set
        // Each posting: PostingsEnum entry
        totalAllocs += postingEntries;
        totalAllocBytes += postingEntries * 40L;

        // Write workload stats JSON
        if (statsJson != null) {
            try (PrintWriter sw = new PrintWriter(new FileWriter(statsJson))) {
                sw.println("{");
                sw.println("  \"benchmark\": \"luindex\",");
                sw.println("  \"language\": \"java\",");
                sw.println("  \"counters\": {");
                sw.printf("    \"documents_parsed\": %d,%n", docCount);
                sw.printf("    \"tokens_generated\": %d,%n", tokensGenerated);
                sw.printf("    \"unique_terms\": %d,%n", totalTerms);
                sw.printf("    \"posting_entries\": %d,%n", postingEntries);
                sw.printf("    \"input_bytes_read\": %d%n", inputBytesRead);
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
        for (File f : indexDir.toFile().listFiles())
            f.delete();
        indexDir.toFile().delete();
    }
}
