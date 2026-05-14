import java.io.*;
import java.nio.file.*;
import java.util.*;
import org.apache.lucene.index.*;
import org.apache.lucene.search.DocIdSetIterator;
import org.apache.lucene.store.*;
import org.apache.lucene.document.*;

/**
 * DumpAll — opens a Lucene index and dumps every field, term, posting,
 * stored field, and norm to a canonical text format on stdout.
 *
 * Canonical format (one record per line):
 *
 *   SEGMENT <seg_name> maxDoc=<N> codec=<name>
 *   FIELD <seg_name> <field_name>
 *   TERM <seg_name> <field_name> <term> docFreq=<N>
 *   POSTING <seg_name> <field_name> <term> doc=<D> freq=<F> pos=[p0,p1,...]
 *   STORED <seg_name> <docID> <field_name> <type> <value>
 *   NORM <seg_name> <field_name> <docID> <value>
 *
 * Lines are emitted in deterministic lexicographic order per section:
 *   - Segments: in index order (segment 0, 1, 2, ...)
 *   - Fields: lexicographic by field name within each segment
 *   - Terms: lexicographic by term text within each field
 *   - Postings: by doc ID within each term
 *   - Stored fields: by docID, then field name
 *   - Norms: by docID within each field
 *
 * Usage:
 *   java -cp .:lucene-core.jar DumpAll <index_dir> [seg0 seg1 ...]
 */
public class DumpAll {

    public static void main(String[] args) throws Exception {
        if (args.length < 1) {
            System.err.println("Usage: DumpAll <index_dir>");
            System.exit(1);
        }
        String indexDir = args[0];

        Directory dir = new NIOFSDirectory(Paths.get(indexDir));
        DirectoryReader reader = DirectoryReader.open(dir);

        List<LeafReaderContext> leaves = reader.leaves();

        PrintStream out = System.out;

        for (LeafReaderContext ctx : leaves) {
            LeafReader leaf = ctx.reader();
            SegmentReader sr = null;
            if (leaf instanceof SegmentReader) {
                sr = (SegmentReader) leaf;
            }

            String segName = (sr != null) ? sr.getSegmentInfo().info.name : ("leaf" + ctx.ord);
            int maxDoc = leaf.maxDoc();
            String codecName = (sr != null) ? sr.getSegmentInfo().info.getCodec().getName() : "unknown";

            out.println("SEGMENT " + segName + " maxDoc=" + maxDoc + " codec=" + codecName);

            FieldInfos fieldInfos = leaf.getFieldInfos();

            // Collect fields sorted by name
            List<String> fieldNames = new ArrayList<>();
            for (FieldInfo fi : fieldInfos) {
                fieldNames.add(fi.name);
            }
            Collections.sort(fieldNames);

            // ----------------------------------------------------------------
            // Terms + Postings
            // ----------------------------------------------------------------
            for (String fieldName : fieldNames) {
                FieldInfo fi = fieldInfos.fieldInfo(fieldName);
                // Only dump indexed fields
                if (fi.getIndexOptions() == IndexOptions.NONE) continue;

                out.println("FIELD " + segName + " " + fieldName);

                Terms terms = leaf.terms(fieldName);
                if (terms == null) continue;

                TermsEnum te = terms.iterator();
                while (te.next() != null) {
                    String termText = te.term().utf8ToString();
                    int docFreq = te.docFreq();

                    out.println("TERM " + segName + " " + fieldName + " " + termText
                                + " docFreq=" + docFreq);

                    // Postings: positions if available
                    boolean hasPositions = fi.getIndexOptions().compareTo(IndexOptions.DOCS_AND_FREQS_AND_POSITIONS) >= 0;

                    PostingsEnum pe;
                    if (hasPositions) {
                        pe = te.postings(null, PostingsEnum.POSITIONS);
                    } else {
                        pe = te.postings(null, PostingsEnum.FREQS);
                    }

                    int docID;
                    while ((docID = pe.nextDoc()) != DocIdSetIterator.NO_MORE_DOCS) {
                        int freq = pe.freq();
                        if (hasPositions) {
                            StringBuilder posList = new StringBuilder("[");
                            for (int i = 0; i < freq; i++) {
                                if (i > 0) posList.append(",");
                                posList.append(pe.nextPosition());
                            }
                            posList.append("]");
                            out.println("POSTING " + segName + " " + fieldName + " " + termText
                                        + " doc=" + docID + " freq=" + freq + " pos=" + posList);
                        } else {
                            out.println("POSTING " + segName + " " + fieldName + " " + termText
                                        + " doc=" + docID + " freq=" + freq + " pos=[]");
                        }
                    }
                }
            }

            // ----------------------------------------------------------------
            // Stored fields (by docID, then field name)
            // ----------------------------------------------------------------
            StoredFields storedFields = leaf.storedFields();
            for (int docID = 0; docID < maxDoc; docID++) {
                Document doc = storedFields.document(docID);
                List<IndexableField> fields = new ArrayList<>(doc.getFields());
                // Sort by field name for determinism
                fields.sort(Comparator.comparing(IndexableField::name));

                for (IndexableField f : fields) {
                    String type;
                    String value;
                    if (f.numericValue() != null) {
                        Number n = f.numericValue();
                        if (n instanceof Integer) {
                            type = "INT";
                            value = n.toString();
                        } else if (n instanceof Long) {
                            type = "LONG";
                            value = n.toString();
                        } else if (n instanceof Float) {
                            type = "FLOAT";
                            value = n.toString();
                        } else {
                            type = "DOUBLE";
                            value = n.toString();
                        }
                    } else if (f.binaryValue() != null) {
                        type = "BINARY";
                        // hex encode
                        byte[] bytes = f.binaryValue().bytes;
                        int off = f.binaryValue().offset;
                        int len = f.binaryValue().length;
                        StringBuilder sb = new StringBuilder();
                        for (int i = 0; i < len; i++) {
                            sb.append(String.format("%02x", bytes[off + i] & 0xFF));
                        }
                        value = sb.toString();
                    } else {
                        type = "STRING";
                        value = f.stringValue();
                    }
                    out.println("STORED " + segName + " " + docID + " " + f.name() + " " + type + " " + value);
                }
            }

            // ----------------------------------------------------------------
            // Norms (only for indexed fields that have norms)
            // ----------------------------------------------------------------
            for (String fieldName : fieldNames) {
                FieldInfo fi = fieldInfos.fieldInfo(fieldName);
                if (fi.getIndexOptions() == IndexOptions.NONE) continue;
                if (fi.omitsNorms()) continue;

                NumericDocValues norms = leaf.getNormValues(fieldName);
                if (norms == null) continue;

                int docID;
                while ((docID = norms.nextDoc()) != DocIdSetIterator.NO_MORE_DOCS) {
                    out.println("NORM " + segName + " " + fieldName + " " + docID + " " + norms.longValue());
                }
            }
        }

        reader.close();
        dir.close();
    }
}
