import org.apache.lucene.analysis.TokenStream;
import org.apache.lucene.analysis.standard.StandardAnalyzer;
import org.apache.lucene.analysis.tokenattributes.*;

import java.io.*;

/**
 * For each line of the input (tab-separated doc: title\tdate\tbody),
 * emit one TSV line per token from the "contents" analysis:
 *   doc_id \t term \t start \t end \t type \t posinc
 *
 * Usage: java -cp .:lib/* LuceneTokenStreamDumper <linedoc> <out.tsv> [--fields=tso|tsmf|all]
 *   tso  = type,start,end          (M2 diff-1)
 *   tsmf = term,start,end,type     (M3 diff-2)
 *   all  = term,start,end,type,posinc (M5 diff-4)
 * Default: all.
 */
public class LuceneTokenStreamDumper {
    public static void main(String[] args) throws Exception {
        if (args.length < 2) {
            System.err.println("Usage: LuceneTokenStreamDumper <linedoc> <out.tsv> [--fields=...]");
            System.exit(1);
        }
        String input = args[0], out = args[1];
        String fields = "all";
        for (int i = 2; i < args.length; i++) {
            if (args[i].startsWith("--fields=")) fields = args[i].substring(9);
        }

        try (StandardAnalyzer analyzer = new StandardAnalyzer();
             BufferedReader br = new BufferedReader(new FileReader(input));
             PrintWriter pw = new PrintWriter(new FileWriter(out))) {

            int docId = 0;
            String line;
            while ((line = br.readLine()) != null) {
                String[] parts = line.split("\t", 3);
                String body = parts.length >= 3 ? parts[2] : "";
                try (TokenStream ts = analyzer.tokenStream("contents", new StringReader(body))) {
                    CharTermAttribute term = ts.addAttribute(CharTermAttribute.class);
                    OffsetAttribute off    = ts.addAttribute(OffsetAttribute.class);
                    TypeAttribute type     = ts.addAttribute(TypeAttribute.class);
                    PositionIncrementAttribute pia = ts.addAttribute(PositionIncrementAttribute.class);
                    ts.reset();
                    while (ts.incrementToken()) {
                        String t = term.toString();
                        int s = off.startOffset(), e = off.endOffset();
                        String ty = type.type();
                        int pi = pia.getPositionIncrement();
                        switch (fields) {
                            case "tso":   pw.println(docId + "\t" + ty + "\t" + s + "\t" + e); break;
                            case "tsmf":  pw.println(docId + "\t" + t  + "\t" + s + "\t" + e + "\t" + ty); break;
                            case "all":   pw.println(docId + "\t" + t  + "\t" + s + "\t" + e + "\t" + ty + "\t" + pi); break;
                            default: throw new IllegalArgumentException("bad fields");
                        }
                    }
                    ts.end();
                }
                docId++;
            }
        }
    }
}
