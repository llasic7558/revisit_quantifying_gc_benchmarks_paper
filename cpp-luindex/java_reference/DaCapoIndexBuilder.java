// cpp-luindex/java_reference/DaCapoIndexBuilder.java
//
// Phase 9 reference indexer. Mirrors cpp-luindex/Luindex.cpp (after
// Phase 9 Task 5 revert) so the two indexers index the same data the
// same way and any divergence is purely the cpp port.
//
// Usage:
//   javac -cp <lucene-core>:<lucene-analysis-common> DaCapoIndexBuilder.java
//   java  -cp .:<lucene jars> DaCapoIndexBuilder <output-dir> <input-file> [more inputs ...]

import java.io.BufferedReader;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;

import java.util.ArrayList;
import java.util.List;

import org.apache.lucene.analysis.standard.StandardAnalyzer;
import org.apache.lucene.document.Document;
import org.apache.lucene.document.Field;
import org.apache.lucene.document.StoredField;
import org.apache.lucene.document.StringField;
import org.apache.lucene.document.TextField;
import org.apache.lucene.index.IndexWriter;
import org.apache.lucene.index.IndexWriterConfig;
import org.apache.lucene.index.IndexWriterConfig.OpenMode;
import org.apache.lucene.index.NoMergePolicy;
import org.apache.lucene.index.TieredMergePolicy;
import org.apache.lucene.store.FSDirectory;

public class DaCapoIndexBuilder {

    public static void main(String[] args) throws Exception {
        // FP-T6 (fair-perf): scan argv for --merging opt-in flag so the Java
        // reference defaults to NoMergePolicy (matching cpp-luindex's
        // structural choice). --merging restores DaCapo-stock TieredMergePolicy.
        boolean useMerging = false;
        List<String> positional = new ArrayList<>(args.length);
        for (String a : args) {
            if ("--merging".equals(a)) {
                useMerging = true;
            } else {
                positional.add(a);
            }
        }

        if (positional.size() < 2) {
            System.err.println("Usage: DaCapoIndexBuilder [--merging] <output-dir> <input-file> [more inputs ...]");
            System.exit(2);
        }

        if (useMerging) {
            System.err.println("DaCapoIndexBuilder: merge policy = TieredMergePolicy (DaCapo default)");
        } else {
            System.err.println("DaCapoIndexBuilder: merge policy = NoMergePolicy   (matches cpp-luindex; pass --merging to use TieredMergePolicy)");
        }

        Path outputDir = Paths.get(positional.get(0));
        long docCount = 0;
        long lineNum  = 0;

        try (FSDirectory dir = FSDirectory.open(outputDir);
             StandardAnalyzer analyzer = new StandardAnalyzer()) {

            IndexWriterConfig cfg = new IndexWriterConfig(analyzer);
            cfg.setOpenMode(OpenMode.CREATE);
            // Phase 9 Task 8: cpp-lusearch DirectoryReader does not handle CFS
            // (compound file segments — `_0.cfs` / `_0.cfe`) yet. Force the
            // writer to emit individual per-file segment artefacts so the
            // four-way harness's J/cpp and cpp/cpp cells can read the index.
            cfg.setUseCompoundFile(false);

            if (useMerging) {
                // Belt-and-braces: even with setUseCompoundFile(false), background
                // merges can repackage segments into CFS once the merged segment
                // exceeds the no-CFS-ratio threshold. Pin the threshold to 0 so
                // merged segments stay non-compound as well.
                ((TieredMergePolicy) cfg.getMergePolicy()).setNoCFSRatio(0.0);
            } else {
                // FP-T6: cpp-luindex never merges, so for a matched-configuration
                // perf comparison the Java reference must not merge either.
                cfg.setMergePolicy(NoMergePolicy.INSTANCE);
            }

            try (IndexWriter writer = new IndexWriter(dir, cfg)) {
                for (int i = 1; i < positional.size(); ++i) {
                    try (BufferedReader br = Files.newBufferedReader(Paths.get(positional.get(i)), StandardCharsets.UTF_8)) {
                        String line;
                        while ((line = br.readLine()) != null) {
                            ++lineNum;
                            // Parse line: title\tdate\tbody  (DaCapo line-doc format).
                            String[] parts = line.split("\t", -1);
                            if (parts.length < 3) {
                                continue;
                            }
                            String title    = parts[0];   // becomes "path"
                            String date     = parts[1];   // becomes "modified"
                            String body     = parts[2];   // becomes "contents"

                            Document doc = new Document();
                            doc.add(new StringField("path",     title, Field.Store.YES));
                            doc.add(new TextField  ("contents", body,  Field.Store.NO));
                            doc.add(new StoredField("modified", date));
                            writer.addDocument(doc);
                            ++docCount;
                        }
                    }
                }
                writer.commit();
            }
        }

        System.out.println("DaCapoIndexBuilder: indexed " + docCount + " documents from " +
                           (positional.size() - 1) + " file(s) into " + outputDir);
    }
}
