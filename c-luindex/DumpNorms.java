import org.apache.lucene.analysis.standard.StandardAnalyzer;
import org.apache.lucene.document.*;
import org.apache.lucene.index.*;
import org.apache.lucene.store.FSDirectory;

import java.io.*;
import java.nio.file.*;

/**
 * Indexes DaCapo linedoc input and dumps per-doc norm values for the "contents" field.
 * Usage: java -cp .:lib/* DumpNorms <linedoc-file> <output-file>
 */
public class DumpNorms {
    public static void main(String[] args) throws Exception {
        String inputFile = args[0];
        String outputFile = args[1];
        Path indexDir = Files.createTempDirectory("lucene-norm-dump-");

        // Index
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
                        String[] parts = line.split("\t", 3);
                        if (parts.length < 3) continue;
                        Document doc = new Document();
                        FieldType ct = new FieldType();
                        ct.setStored(false);
                        ct.setIndexOptions(IndexOptions.DOCS_AND_FREQS);
                        ct.setTokenized(true);
                        ct.freeze();
                        doc.add(new Field("contents", parts[2], ct));
                        writer.addDocument(doc);
                        docCount++;
                    }
                }
                writer.forceMerge(1);
            }
        }

        // Dump norms
        try (FSDirectory dir = FSDirectory.open(indexDir);
             DirectoryReader reader = DirectoryReader.open(dir);
             PrintWriter out = new PrintWriter(new FileWriter(outputFile))) {
            for (LeafReaderContext ctx : reader.leaves()) {
                NumericDocValues norms = ctx.reader().getNormValues("contents");
                int maxDoc = ctx.reader().maxDoc();
                for (int d = 0; d < maxDoc; d++) {
                    norms.advanceExact(d);
                    long normValue = norms.longValue();
                    out.println(d + "\t" + normValue + "\t" + (normValue & 0xFF));
                }
            }
        }
        System.out.println("Dumped norms for " + docCount + " docs -> " + outputFile);

        for (File f : indexDir.toFile().listFiles()) f.delete();
        indexDir.toFile().delete();
    }
}
