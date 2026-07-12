import org.apache.derbyTesting.system.oe.client.Submitter;
import org.apache.derbyTesting.system.oe.util.OERandom;

public final class DaCapoH2TxnOracle {
    private static final long SEED = 897523978813691L;
    private static final int SEED_STEP = 100000;

    private static int typeFor(int r) {
        for (int i = 0; i < Submitter.TX_CUM_PROB.length; i++) {
            if (r <= Submitter.TX_CUM_PROB[i]) return i;
        }
        return -1;
    }

    public static void main(String[] args) {
        int transactions = args.length > 0 ? Integer.parseInt(args[0]) : 400;
        int[] counts = new int[Submitter.TX_NAME.length];
        OERandom rng = new OERandom(0, SEED);
        for (int i = 0; i < transactions; i++) {
            rng.setSeed(SEED + (long) i * SEED_STEP);
            int type = typeFor(rng.randomInt(1, 1000));
            counts[type]++;
        }
        for (int i = 0; i < counts.length; i++) {
            System.out.printf("%s\t%d%n", Submitter.TX_NAME[i], counts[i]);
        }
    }
}
