// IndexDacapoSmall.java — reindex the DaCapo lusearch corpus with current Lucene 9.7.0.
//
// Reads line-doc files in DaCapo's format:
//   <title>TAB<date>TAB<body>
// and writes a Lucene index with fields:
//   title    (StringField, stored)
//   modified (StoredField, string)
//   contents (TextField, stored)
//   path     (StringField, stored) — relative doc number path
//
// This matches the field layout of DaCapo's org.dacapo.luindex.Index.getLuceneDocFromLine.
// The resulting index uses the current default codec (Lucene95 from Lucene 9.7.0 SNAPSHOT),
// which is the same format that cpp-common Phase 2 readers handle.
//
// Usage:
//   java IndexDacapoSmall <linedoc-file1> [<linedoc-file2> ...] <output-dir>
//
// The last argument is always the output directory.

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;
import org.apache.lucene.analysis.standard.StandardAnalyzer;
import org.apache.lucene.document.*;
import org.apache.lucene.index.*;
import org.apache.lucene.store.*;

public class IndexDacapoSmall {

    // Field separator in DaCapo line-doc format
    private static final char SEP = '\t';

    public static void main(String[] argv) throws Exception {
        if (argv.length < 2) {
            System.err.println(
                "usage: IndexDacapoSmall <linedoc-file1> [<linedoc-file2> ...] <output-dir>");
            System.exit(2);
        }

        // Last argument is the output directory; all others are input files.
        Path outDir = Paths.get(argv[argv.length - 1]);
        List<Path> inputFiles = new ArrayList<>();
        for (int i = 0; i < argv.length - 1; i++) {
            inputFiles.add(Paths.get(argv[i]));
        }

        // Wipe and recreate the output directory.
        if (Files.exists(outDir)) {
            Files.walk(outDir)
                 .sorted(Comparator.reverseOrder())
                 .forEach(p -> { try { Files.delete(p); } catch (IOException ignored) {} });
        }
        Files.createDirectories(outDir);

        Directory dir = NIOFSDirectory.open(outDir);
        IndexWriterConfig cfg = new IndexWriterConfig(new StandardAnalyzer());
        // NoMergePolicy: each addDocument flushes independently — produces a clean
        // single-segment index after commit (Lucene consolidates during commit/optimize).
        // We use the default MergePolicy so DaCapo's "Optimizing..." step merges to 1 seg.
        cfg.setUseCompoundFile(false);

        int totalDocs = 0;
        try (IndexWriter w = new IndexWriter(dir, cfg)) {
            for (Path inputFile : inputFiles) {
                System.out.println("Adding documents from " + inputFile.getFileName() + ":");
                int docsInFile = indexLineDoc(w, inputFile);
                totalDocs += docsInFile;
                System.out.println(inputFile.getFileName() + ": " + docsInFile + " docs");
            }
            System.out.println("Optimizing...");
            w.forceMerge(1);
            w.commit();
        }

        System.out.println("Indexed " + totalDocs + " documents to " + outDir);
        dir.close();
    }

    private static int indexLineDoc(IndexWriter w, Path file) throws IOException {
        int count = 0;
        try (BufferedReader reader = Files.newBufferedReader(file, StandardCharsets.UTF_8)) {
            String line;
            while ((line = reader.readLine()) != null) {
                Document doc = getLuceneDocFromLine(line, count);
                if (doc != null) {
                    w.addDocument(doc);
                    ++count;
                }
            }
        }
        return count;
    }

    private static Document getLuceneDocFromLine(String line, int docIndex) {
        // Split on the first two TABs: title, date, body
        int sep1 = line.indexOf(SEP);
        if (sep1 < 0) return null;
        int sep2 = line.indexOf(SEP, sep1 + 1);
        if (sep2 < 0) return null;

        String title    = line.substring(0, sep1);
        String modified = line.substring(sep1 + 1, sep2);
        String body     = line.substring(sep2 + 1);

        Document doc = new Document();
        // title: stored, indexed (no analysis — exact title match)
        doc.add(new StringField("title", title, Field.Store.YES));
        // modified: stored as string (DaCapo uses StringField for date)
        doc.add(new Field("modified", modified,
                    new FieldType(StringField.TYPE_STORED)));
        // contents: the body text — analysed and stored (this is what lusearch searches)
        doc.add(new TextField("contents", body, Field.Store.YES));
        // path: string path label (DaCapo uses the file path; we use a doc-number stand-in)
        doc.add(new StringField("path", "doc" + docIndex, Field.Store.YES));
        return doc;
    }
}
