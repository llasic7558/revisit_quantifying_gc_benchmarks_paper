package edu.cmu.graphchi.apps;

import java.io.File;
import java.io.FileInputStream;
import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.util.Random;

import edu.cmu.graphchi.datablocks.FloatConverter;
import edu.cmu.graphchi.engine.GraphChiEngine;
import edu.cmu.graphchi.preprocessing.FastSharder;
import edu.cmu.graphchi.util.HugeDoubleMatrix;

/**
 * Reference Java runner for c-graphchi validation.
 *
 * Runs the unmodified ALSMatrixFactorization engine, but:
 *   - Pins initial factors to new Random(seed) (default 42) via reflection
 *     into HugeDoubleMatrix.data.
 *   - Runs engine.run(w, 1) five times instead of run(w, 5) — each call
 *     makes ctx.isLastIteration() return true, so update() accumulates
 *     squared-error into the rmse field every iter.
 *   - After each run, reads the rmse field (squared error sum) and emits
 *     sqrt(rmse / numEdges) to stderr as iter=<i> rmse=<v>.
 *
 * Usage: java -cp PatchedALS.jar PatchedALS <mm-path> <nshards> [<seed>]
 */
public class PatchedALS {

    public static void main(String[] args) throws Exception {
        if (args.length < 2) {
            System.err.println("Usage: PatchedALS <mm-path> <nshards> [<seed>]");
            System.exit(2);
        }
        String input = args[0];
        int    ns    = Integer.parseInt(args[1]);
        long   seed  = (args.length >= 3) ? Long.parseLong(args[2]) : 42L;
        int    D     = 20;

        FastSharder<Integer, Float> sharder =
            ALSMatrixFactorization.createSharder(input, ns);
        File ifile = new File(
            edu.cmu.graphchi.ChiFilenames.getFilenameIntervals(input, ns));
        if (!ifile.exists() || !new File(input + ".matrixinfo").exists()) {
            sharder.shard(new FileInputStream(new File(input)),
                          FastSharder.GraphInputFormat.MATRIXMARKET);
        }

        ALSMatrixFactorization w = new ALSMatrixFactorization(D, input, ns);
        GraphChiEngine<Integer, Float> engine = new GraphChiEngine<>(input, ns);
        engine.setEdataConverter(new FloatConverter());
        engine.setEnableDeterministicExecution(false);
        engine.setVertexDataConverter(null);
        engine.setModifiesInedges(false);
        engine.setModifiesOutedges(false);

        // Force vertexValueMatrix allocation via a 1-iter run, then re-seed.
        // This wastes one iter of ALS work (updating against random init
        // factors), but we re-seed to clean state right after.
        engine.run(w, 1);
        seedFactors(w, seed);

        long numEdges = readMatrixNNZ(input);
        Field rmseField = ALSMatrixFactorization.class.getDeclaredField("rmse");
        rmseField.setAccessible(true);

        for (int it = 0; it < 5; it++) {
            rmseField.setDouble(w, 0.0);
            engine.run(w, 1);
            double sq = rmseField.getDouble(w);
            double rmse = Math.sqrt(sq / numEdges);
            System.err.printf("iter=%d rmse=%.10g%n", it, rmse);
        }
        System.out.println("PatchedALS done");
    }

    private static void seedFactors(ALSMatrixFactorization w, long seed) throws Exception {
        Field vmField = ALSMatrixFactorization.class.getDeclaredField("vertexValueMatrix");
        vmField.setAccessible(true);
        HugeDoubleMatrix vm = (HugeDoubleMatrix) vmField.get(w);

        Field dataField = HugeDoubleMatrix.class.getDeclaredField("data");
        dataField.setAccessible(true);
        double[][] data = (double[][]) dataField.get(vm);

        Field nrowsF = HugeDoubleMatrix.class.getDeclaredField("nrows");
        Field ncolsF = HugeDoubleMatrix.class.getDeclaredField("ncols");
        Field blockF = HugeDoubleMatrix.class.getDeclaredField("BLOCKSIZE");
        nrowsF.setAccessible(true); ncolsF.setAccessible(true); blockF.setAccessible(true);
        long nrows = nrowsF.getLong(vm);
        long ncols = ncolsF.getLong(vm);
        int  BLOCKSIZE = blockF.getInt(vm);

        // data[blockIdx][indexInBlock] where:
        //   flat = row*ncols + col
        //   blockIdx = flat / BLOCKSIZE
        //   indexInBlock = flat % BLOCKSIZE
        // BLOCKSIZE is aligned so each row is contiguous within a block.
        Random r = new Random(seed);
        for (long row = 0; row < nrows; row++) {
            for (long col = 0; col < ncols; col++) {
                long flat = row * ncols + col;
                int blockIdx = (int) (flat / BLOCKSIZE);
                int indexInBlock = (int) (flat % BLOCKSIZE);
                data[blockIdx][indexInBlock] = r.nextDouble();
            }
        }
    }

    private static long readMatrixNNZ(String input) throws Exception {
        java.io.BufferedReader r = new java.io.BufferedReader(
            new java.io.FileReader(input + ".matrixinfo"));
        try {
            String[] p = r.readLine().trim().split("\\s+");
            return Long.parseLong(p[2]);
        } finally {
            r.close();
        }
    }
}
