import com.google.zxing.*;
import com.google.zxing.client.j2se.BufferedImageLuminanceSource;
import javax.imageio.ImageIO;
import java.awt.image.BufferedImage;
import java.io.*;
import java.nio.file.*;

/** Dumps Java's LuminanceSource grayscale bytes: "W H" then H rows of
 *  space-separated 0..255 values. Mirrors what HybridBinarizer consumes. */
public class DumpLuminance {
  public static void main(String[] a) throws Exception {
    BufferedImage img = ImageIO.read(new File(a[0]));
    LuminanceSource src = new BufferedImageLuminanceSource(img);
    int w = src.getWidth(), h = src.getHeight();
    try (BufferedWriter wr = Files.newBufferedWriter(Paths.get(a[1]))) {
      wr.write(w + " " + h + "\n");
      byte[] row = null;
      for (int y = 0; y < h; y++) {
        row = src.getRow(y, row);
        StringBuilder sb = new StringBuilder(w * 4);
        for (int x = 0; x < w; x++) {
          if (x > 0) sb.append(' ');
          sb.append(row[x] & 0xFF);
        }
        wr.write(sb.toString()); wr.write("\n");
      }
    }
  }
}
