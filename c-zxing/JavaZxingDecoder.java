import com.google.zxing.*;
import com.google.zxing.client.j2se.BufferedImageLuminanceSource;
import com.google.zxing.common.HybridBinarizer;
import javax.imageio.ImageIO;
import java.io.*;
import java.nio.file.*;
import java.util.*;

/**
 * Golden reference generator for c-zxing validation.
 * Usage: java -cp javase-3.5.2-jar-with-dependencies.jar:. JavaZxingDecoder <input-dir> <output-tsv>
 */
public class JavaZxingDecoder {
    public static void main(String[] args) throws Exception {
        String inputDir = args[0];
        String outputTsv = args[1];

        Map<DecodeHintType, Object> hints = new EnumMap<>(DecodeHintType.class);
        hints.put(DecodeHintType.TRY_HARDER, Boolean.TRUE);
        hints.put(DecodeHintType.POSSIBLE_FORMATS, EnumSet.allOf(BarcodeFormat.class));

        List<Path> files = new ArrayList<>();
        Files.walk(Paths.get(inputDir))
             .filter(Files::isRegularFile)
             .filter(p -> {
                 String n = p.getFileName().toString().toLowerCase();
                 return n.endsWith(".jpg") || n.endsWith(".jpeg") || n.endsWith(".png") ||
                        n.endsWith(".gif") || n.endsWith(".bmp");
             })
             .sorted()
             .forEach(files::add);

        int decoded = 0;
        try (PrintWriter pw = new PrintWriter(new FileWriter(outputTsv))) {
            pw.println("filepath\tformat\ttext");
            for (Path file : files) {
                try {
                    var image = ImageIO.read(file.toFile());
                    if (image == null) {
                        pw.println(file + "\tLOAD_ERROR\t");
                        continue;
                    }
                    var source = new BufferedImageLuminanceSource(image);
                    var bitmap = new BinaryBitmap(new HybridBinarizer(source));
                    var reader = new MultiFormatReader();
                    Result result = reader.decode(bitmap, hints);
                    String text = result.getText()
                        .replace("\t", "\\t")
                        .replace("\n", "\\n")
                        .replace("\r", "\\r");
                    pw.println(file + "\t" + result.getBarcodeFormat() + "\t" + text);
                    decoded++;
                } catch (NotFoundException e) {
                    pw.println(file + "\tNOT_FOUND\t");
                }
            }
        }
        System.out.println("Wrote " + outputTsv + ": " + decoded + "/" + files.size() + " decoded");
    }
}
