import com.google.zxing.*;
import com.google.zxing.common.HybridBinarizer;
import com.google.zxing.common.BitMatrix;
import com.google.zxing.client.j2se.BufferedImageLuminanceSource;
import javax.imageio.ImageIO;
import java.awt.image.BufferedImage;
import java.io.*;
import java.nio.file.*;

public class DumpBinarizer {
  public static void main(String[] a) throws Exception {
    // args: <image-path> <out-txt>
    BufferedImage img = ImageIO.read(new File(a[0]));
    LuminanceSource src = new BufferedImageLuminanceSource(img);
    BinaryBitmap bb = new BinaryBitmap(new HybridBinarizer(src));
    BitMatrix m = bb.getBlackMatrix();
    try (BufferedWriter w = Files.newBufferedWriter(Paths.get(a[1]))) {
      w.write(m.getWidth() + " " + m.getHeight() + "\n");
      for (int y = 0; y < m.getHeight(); y++) {
        StringBuilder sb = new StringBuilder(m.getWidth());
        for (int x = 0; x < m.getWidth(); x++) sb.append(m.get(x, y) ? '1' : '0');
        w.write(sb.toString()); w.write("\n");
      }
    }
  }
}
