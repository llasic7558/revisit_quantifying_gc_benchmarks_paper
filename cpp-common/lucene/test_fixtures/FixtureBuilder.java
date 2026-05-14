import java.io.*;
import java.nio.file.*;
import java.util.*;
import org.apache.lucene.analysis.standard.StandardAnalyzer;
import org.apache.lucene.document.*;
import org.apache.lucene.index.*;
import org.apache.lucene.store.*;

/**
 * FixtureBuilder — writes deterministic Lucene 9.7.0 indexes used as C++ port test fixtures.
 *
 * Usage:
 *   FixtureBuilder tiny_index           — 3 docs, 2 fields, 1 segment
 *   FixtureBuilder multi_segment        — 20 docs, 2 fields, 4 segments
 *
 * All indexes are written with:
 *   - Lucene90Codec (default codec)
 *   - useCompoundFile = false  (so .tim, .doc, .pos, etc. are separate files)
 *   - NoMergePolicy           (so each flush() produces a distinct segment)
 *   - StandardAnalyzer        (lowercases, removes stop-words for "contents" field)
 */
public class FixtureBuilder {

    public static void main(String[] args) throws Exception {
        if (args.length < 1) {
            System.err.println("Usage: FixtureBuilder <output_dir> [tiny|multi]");
            System.exit(1);
        }
        String outDir = args[0];
        String mode = args.length >= 2 ? args[1] : detectMode(outDir);

        wipeDir(outDir);
        Files.createDirectories(Paths.get(outDir));

        switch (mode) {
            case "tiny":   buildTiny(outDir);   break;
            case "multi":  buildMulti(outDir);  break;
            default:
                System.err.println("Unknown mode: " + mode + ". Use tiny or multi.");
                System.exit(1);
        }
        System.out.println("Built fixture: " + outDir + " (mode=" + mode + ")");
    }

    private static String detectMode(String outDir) {
        String base = Paths.get(outDir).getFileName().toString();
        if (base.contains("tiny"))  return "tiny";
        if (base.contains("multi")) return "multi";
        return "tiny";
    }

    private static void wipeDir(String path) throws IOException {
        Path p = Paths.get(path);
        if (!Files.exists(p)) return;
        Files.walk(p)
             .sorted(Comparator.reverseOrder())
             .forEach(f -> { try { Files.delete(f); } catch (IOException ignored) {} });
    }

    // -------------------------------------------------------------------------
    // tiny_index: 3 documents, 2 fields ("contents" TextField, "path" StringField)
    //             1 segment, no deletions.
    // -------------------------------------------------------------------------
    private static void buildTiny(String outDir) throws Exception {
        Directory dir = new NIOFSDirectory(Paths.get(outDir));
        IndexWriterConfig cfg = new IndexWriterConfig(new StandardAnalyzer());
        cfg.setMergePolicy(NoMergePolicy.INSTANCE);
        cfg.setUseCompoundFile(false);
        // Use default codec (Lucene99 in 9.7.0 SNAPSHOT — whatever is default)
        IndexWriter w = new IndexWriter(dir, cfg);

        Document d1 = new Document();
        d1.add(new TextField("contents", "the quick brown fox", Field.Store.YES));
        d1.add(new StringField("path", "doc1", Field.Store.YES));
        w.addDocument(d1);

        Document d2 = new Document();
        d2.add(new TextField("contents", "the lazy dog", Field.Store.YES));
        d2.add(new StringField("path", "doc2", Field.Store.YES));
        w.addDocument(d2);

        Document d3 = new Document();
        d3.add(new TextField("contents", "quick brown lazy fox dog", Field.Store.YES));
        d3.add(new StringField("path", "doc3", Field.Store.YES));
        w.addDocument(d3);

        w.commit();
        w.close();
        dir.close();
    }

    // -------------------------------------------------------------------------
    // multi_segment: 20 documents across 4 segments (5 docs each)
    // -------------------------------------------------------------------------
    private static void buildMulti(String outDir) throws Exception {
        Directory dir = new NIOFSDirectory(Paths.get(outDir));
        IndexWriterConfig cfg = new IndexWriterConfig(new StandardAnalyzer());
        cfg.setMergePolicy(NoMergePolicy.INSTANCE);
        cfg.setUseCompoundFile(false);
        IndexWriter w = new IndexWriter(dir, cfg);

        String[] texts = {
            "apple banana cherry date elderberry",
            "fig grape honeydew iceberg jackfruit",
            "kiwi lemon mango nectarine orange",
            "papaya quince raspberry strawberry tangerine",
            "ugli vanilla watermelon ximenia yuzu",
            "zucchini apple banana cherry date",
            "elderberry fig grape honeydew iceberg",
            "jackfruit kiwi lemon mango nectarine",
            "orange papaya quince raspberry strawberry",
            "tangerine ugli vanilla watermelon ximenia",
            "yuzu zucchini apple banana cherry",
            "date elderberry fig grape honeydew",
            "iceberg jackfruit kiwi lemon mango",
            "nectarine orange papaya quince raspberry",
            "strawberry tangerine ugli vanilla watermelon",
            "ximenia yuzu zucchini apple banana",
            "cherry date elderberry fig grape",
            "honeydew iceberg jackfruit kiwi lemon",
            "mango nectarine orange papaya quince",
            "raspberry strawberry tangerine ugli vanilla"
        };

        for (int i = 0; i < texts.length; i++) {
            Document d = new Document();
            d.add(new TextField("contents", texts[i], Field.Store.YES));
            d.add(new StringField("path", "doc" + (i + 1), Field.Store.YES));
            w.addDocument(d);
            // Flush every 5 docs to produce a new segment
            if ((i + 1) % 5 == 0) {
                w.flush();
            }
        }

        w.commit();
        w.close();
        dir.close();
    }
}
