import org.apache.lucene.util.SmallFloat;

public class VerifySmallFloat {
    public static void main(String[] args) {
        System.out.println("=== intToByte4 ===");
        for (int v : new int[]{0,1,5,10,23,24,25,39,40,41,42,50,100,200,500,
                                1000,2000,5000,10000,15000,16353,20000,50000,100000}) {
            System.out.printf("encode(%d) = %d%n", v, SmallFloat.intToByte4(v));
        }
        System.out.println("\n=== byte4ToInt ===");
        for (int i = 0; i < 256; i++) {
            System.out.printf("decode(%d) = %d%n", i, SmallFloat.byte4ToInt((byte)i));
        }
    }
}
