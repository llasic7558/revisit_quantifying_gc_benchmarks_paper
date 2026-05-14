import org.apache.lucene.analysis.standard.StandardAnalyzer;
import org.apache.lucene.analysis.TokenStream;
import org.apache.lucene.analysis.tokenattributes.CharTermAttribute;
import java.io.*;

/** Count tokens StandardAnalyzer produces for first document body */
public class CountTokens {
    public static void main(String[] args) throws Exception {
        BufferedReader reader = new BufferedReader(new FileReader(args[0]));
        String line = reader.readLine();
        reader.close();
        String[] parts = line.split("\t", 3);
        String body = parts[2];
        System.out.println("Body chars: " + body.length());

        StandardAnalyzer analyzer = new StandardAnalyzer();
        TokenStream ts = analyzer.tokenStream("contents", body);
        CharTermAttribute termAttr = ts.addAttribute(CharTermAttribute.class);
        ts.reset();
        int count = 0;
        String firstTen = "";
        while (ts.incrementToken()) {
            count++;
            if (count <= 10) firstTen += " " + termAttr.toString();
        }
        ts.close();
        analyzer.close();
        System.out.println("Token count: " + count);
        System.out.println("First 10:" + firstTen);

        // Also check SmallFloat encoding
        int encoded = org.apache.lucene.util.SmallFloat.intToByte4(count);
        System.out.println("SmallFloat.intToByte4(" + count + ") = " + encoded);
    }
}
