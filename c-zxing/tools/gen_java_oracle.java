import java.io.*;
import java.nio.file.*;
import java.util.*;

/**
 * Produces the ground-truth TSV for c-zxing validation.
 *
 * Usage:
 *   java -Dfile.encoding=UTF-8 GenJavaOracle <corpus-dir> <output-tsv> <relativize-root>
 *
 * <relativize-root> is the directory that output paths are relativized against
 * (typically the DaCapo zxing data root).
 *
 * TSV format (LF line endings, UTF-8):
 *   path<TAB>status<TAB>format<TAB>text
 * where status is "decoded" or "not_found"; format and text are empty when
 * status=not_found. Multi-barcode images emit multiple rows sharing `path`,
 * sorted by (format, text). See spec 2026-04-16-c-zxing-default-parity-design.md.
 */
final class GenJavaOracle {

    public static void main(String[] args) throws Exception {
        if (args.length != 3) {
            System.err.println("Usage: GenJavaOracle <corpus-dir> <output-tsv> <relativize-root>");
            System.exit(2);
        }
        Path corpus = Paths.get(args[0]).toAbsolutePath().normalize();
        Path outTsv = Paths.get(args[1]).toAbsolutePath().normalize();
        Path relRoot = Paths.get(args[2]).toAbsolutePath().normalize();

        List<Path> files = new ArrayList<>();
        if (Files.isDirectory(corpus)) {
            try (var stream = Files.walk(corpus)) {
                stream.filter(Files::isRegularFile)
                      .filter(GenJavaOracle::isImage)
                      .sorted()
                      .forEach(files::add);
            }
        }

        Map<com.google.zxing.DecodeHintType, Object> hints = new EnumMap<>(com.google.zxing.DecodeHintType.class);
        hints.put(com.google.zxing.DecodeHintType.TRY_HARDER, Boolean.TRUE);
        hints.put(com.google.zxing.DecodeHintType.POSSIBLE_FORMATS,
                  EnumSet.allOf(com.google.zxing.BarcodeFormat.class));

        try (Writer w = new OutputStreamWriter(
                new BufferedOutputStream(new FileOutputStream(outTsv.toFile())),
                java.nio.charset.StandardCharsets.UTF_8)) {
            w.write("path\tstatus\tformat\ttext\n");
            for (Path file : files) {
                String rel = relRoot.relativize(file).toString().replace(File.separatorChar, '/');
                List<String[]> rowsForFile = decodeOne(file, hints);
                if (rowsForFile.isEmpty()) {
                    w.write(rel); w.write("\tnot_found\t\t\n");
                } else {
                    rowsForFile.sort(Comparator.<String[], String>comparing(r -> r[0])
                                               .thenComparing(r -> r[1]));
                    for (String[] r : rowsForFile) {
                        w.write(rel);
                        w.write("\tdecoded\t");
                        w.write(r[0]);
                        w.write("\t");
                        w.write(escape(r[1]));
                        w.write("\n");
                    }
                }
            }
        }
    }

    /** Returns list of (format, text) pairs. Empty list => not_found. */
    private static List<String[]> decodeOne(
            Path file,
            Map<com.google.zxing.DecodeHintType, Object> hints) {
        try {
            var image = javax.imageio.ImageIO.read(file.toFile());
            if (image == null) return new ArrayList<>();
            var source = new com.google.zxing.client.j2se.BufferedImageLuminanceSource(image);
            var bitmap = new com.google.zxing.BinaryBitmap(new com.google.zxing.common.HybridBinarizer(source));
            var single = new com.google.zxing.MultiFormatReader();
            var multi = new com.google.zxing.multi.GenericMultipleBarcodeReader(single);
            com.google.zxing.Result[] results;
            try {
                results = multi.decodeMultiple(bitmap, hints);
            } catch (com.google.zxing.NotFoundException e) {
                return new ArrayList<>();
            }
            if (results == null || results.length == 0) return new ArrayList<>();
            List<String[]> out = new ArrayList<>(results.length);
            for (com.google.zxing.Result r : results) {
                out.add(new String[]{ r.getBarcodeFormat().name(), r.getText() });
            }
            return out;
        } catch (Exception e) {
            return new ArrayList<>();
        }
    }

    private static String escape(String s) {
        StringBuilder out = new StringBuilder(s.length());
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            switch (c) {
                case '\\': out.append("\\\\"); break;
                case '\t': out.append("\\t"); break;
                case '\n': out.append("\\n"); break;
                case '\r': out.append("\\r"); break;
                default:   out.append(c);
            }
        }
        return out.toString();
    }

    private static boolean isImage(Path p) {
        String n = p.getFileName().toString().toLowerCase(Locale.ROOT);
        return n.endsWith(".jpg") || n.endsWith(".jpeg") || n.endsWith(".png")
            || n.endsWith(".gif") || n.endsWith(".bmp");
    }
}
