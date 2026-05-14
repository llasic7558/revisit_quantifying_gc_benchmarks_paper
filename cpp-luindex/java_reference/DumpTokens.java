// Phase 9 Task 4 — Java reference for cpp StandardAnalyzer token dump.
//
// Prints the token stream produced by Lucene's StandardAnalyzer for the
// canonical input "hello world lucene quick fox". Used to validate the
// cpp-side test_phase9_standard_analyzer_dump output token-for-token.
import org.apache.lucene.analysis.standard.StandardAnalyzer;
import org.apache.lucene.analysis.tokenattributes.CharTermAttribute;
import org.apache.lucene.analysis.TokenStream;

public class DumpTokens {
    public static void main(String[] args) throws Exception {
        StandardAnalyzer a = new StandardAnalyzer();
        TokenStream ts = a.tokenStream("contents", "hello world lucene quick fox");
        CharTermAttribute ct = ts.getAttribute(CharTermAttribute.class);
        ts.reset();
        int n = 0;
        while (ts.incrementToken()) {
            System.out.println("  token[" + (++n) + "] = '" + ct.toString() + "'");
        }
        ts.end();
        ts.close();
        System.out.println("Total tokens: " + n);
    }
}
