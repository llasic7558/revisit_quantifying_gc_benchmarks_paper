import org.sunflow.SunflowAPI;
import org.sunflow.core.Display;
import org.sunflow.core.Tesselatable;
import org.sunflow.core.camera.PinholeLens;
import org.sunflow.core.light.TriangleMeshLight;
import org.sunflow.core.primitive.Sphere;
import org.sunflow.core.primitive.TriangleMesh;
import org.sunflow.core.shader.DiffuseShader;
import org.sunflow.core.shader.GlassShader;
import org.sunflow.core.shader.MirrorShader;
import org.sunflow.core.tesselatable.Teapot;
import org.sunflow.image.Color;
import org.sunflow.math.Matrix4;
import org.sunflow.math.Point3;
import org.sunflow.math.Vector3;
import org.sunflow.system.UI;
import org.sunflow.system.UserInterface;
import org.sunflow.system.UI.Module;
import org.sunflow.system.UI.PrintLevel;

public class LinearProbe implements Display, UserInterface {
    private final int resolution;
    private final int threads;
    private final Color[] linearImage;

    public LinearProbe(int resolution, int threads) {
        this.resolution = resolution;
        this.threads = threads;
        this.linearImage = new Color[resolution * resolution];
        UI.set(this);
    }

    public static void main(String[] args) {
        if (args.length < 2) {
            System.err.println("usage: LinearProbe <x> <y> [resolution] [threads]");
            System.exit(1);
        }
        int x = Integer.parseInt(args[0]);
        int y = Integer.parseInt(args[1]);
        int resolution = args.length > 2 ? Integer.parseInt(args[2]) : 1024;
        int threads = args.length > 3 ? Integer.parseInt(args[3]) : 1;

        LinearProbe probe = new LinearProbe(resolution, threads);
        probe.renderScene();
        probe.printPixel(x, y);
    }

    private void renderScene() {
        new BenchmarkScene().buildAndRender();
    }

    private void printPixel(int x, int y) {
        int px = Math.max(0, Math.min(resolution - 1, x));
        int py = Math.max(0, Math.min(resolution - 1, y));
        Color c = linearImage[px + resolution * py];
        if (c == null) {
            System.out.printf("pixel (%d,%d) missing%n", px, py);
            return;
        }
        Color srgb = c.copy().toNonLinear();
        System.out.printf("pixel (%d,%d)%n", px, py);
        System.out.printf("  linear: %.6f, %.6f, %.6f%n", c.getRGB()[0], c.getRGB()[1], c.getRGB()[2]);
        System.out.printf("  rgb24: 0x%06x%n", srgb.toRGB());
    }

    private class BenchmarkScene extends SunflowAPI {
        void buildAndRender() {
            build();
            render(SunflowAPI.DEFAULT_OPTIONS, LinearProbe.this);
        }

        public void build() {
            parameter("threads", threads);
            parameter("threads.lowPriority", false);
            parameter("resolutionX", resolution);
            parameter("resolutionY", resolution);
            parameter("aa.min", -1);
            parameter("aa.max", 1);
            parameter("filter", "triangle");
            parameter("depths.diffuse", 2);
            parameter("depths.reflection", 2);
            parameter("depths.refraction", 2);
            parameter("bucket.order", "hilbert");
            parameter("bucket.size", 32);
            parameter("gi.engine", "igi");
            parameter("gi.igi.samples", 90);
            parameter("gi.igi.c", 0.000008f);
            options(SunflowAPI.DEFAULT_OPTIONS);
            buildCornellBox();
        }

        private void buildCornellBox() {
            parameter("eye", new Point3(0, 0, -600));
            parameter("target", new Point3(0, 0, 0));
            parameter("up", new Vector3(0, 1, 0));
            parameter("fov", 45.0f);
            camera("main_camera", new PinholeLens());
            parameter("camera", "main_camera");
            options(SunflowAPI.DEFAULT_OPTIONS);

            Color gray = new Color(0.70f, 0.70f, 0.70f);
            Color blue = new Color(0.25f, 0.25f, 0.80f);
            Color red = new Color(0.80f, 0.25f, 0.25f);
            Color emit = new Color(15, 15, 15);

            float minX = -200;
            float maxX = 200;
            float minY = -160;
            float maxY = minY + 400;
            float minZ = -250;
            float maxZ = 200;

            float[] verts = new float[] {
                minX, minY, minZ, maxX, minY, minZ, maxX, minY, maxZ, minX, minY, maxZ,
                minX, maxY, minZ, maxX, maxY, minZ, maxX, maxY, maxZ, minX, maxY, maxZ,
            };
            int[] indices = new int[] { 0, 1, 2, 2, 3, 0, 4, 5, 6, 6, 7, 4, 1,
                2, 5, 5, 6, 2, 2, 3, 6, 6, 7, 3, 0, 3, 4, 4, 7, 3 };

            parameter("diffuse", gray);
            shader("gray_shader", new DiffuseShader());
            parameter("diffuse", red);
            shader("red_shader", new DiffuseShader());
            parameter("diffuse", blue);
            shader("blue_shader", new DiffuseShader());

            parameter("triangles", indices);
            parameter("points", "point", "vertex", verts);
            parameter("faceshaders", new int[] { 0, 0, 0, 0, 1, 1, 0, 0, 2, 2 });
            geometry("walls", new TriangleMesh());
            parameter("shaders", new String[] { "gray_shader", "red_shader", "blue_shader" });
            instance("walls.instance", "walls");

            parameter("points", "point", "vertex", new float[] {
                -50, maxY - 1, -50, 50, maxY - 1, -50, 50, maxY - 1, 50, -50, maxY - 1, 50
            });
            parameter("triangles", new int[] { 0, 1, 2, 2, 3, 0 });
            parameter("radiance", emit);
            parameter("samples", 8);
            TriangleMeshLight light = new TriangleMeshLight();
            light.init("light", this);

            parameter("eta", 1.6f);
            shader("Glass", new GlassShader());
            sphere("glass_sphere", "Glass", -120, minY + 55, -150, 50);

            parameter("color", new Color(0.70f, 0.70f, 0.70f));
            shader("Mirror", new MirrorShader());
            sphere("mirror_sphere", "Mirror", 100, minY + 60, -50, 50);

            geometry("teapot", (Tesselatable) new Teapot());
            parameter("transform", Matrix4.translation(80, -50, 100)
                .multiply(Matrix4.rotateX((float) -Math.PI / 6))
                .multiply(Matrix4.rotateY((float) Math.PI / 4))
                .multiply(Matrix4.rotateX((float) -Math.PI / 2).multiply(Matrix4.scale(1.2f))));
            parameter("shaders", "gray_shader");
            instance("teapot.instance1", "teapot");

            parameter("transform", Matrix4.translation(-80, -160, 50)
                .multiply(Matrix4.rotateY((float) Math.PI / 4))
                .multiply(Matrix4.rotateX((float) -Math.PI / 2).multiply(Matrix4.scale(1.2f))));
            parameter("shaders", "gray_shader");
            instance("teapot.instance2", "teapot");
        }

        private void sphere(String name, String shaderName, float x, float y, float z, float radius) {
            geometry(name, new Sphere());
            parameter("transform", Matrix4.translation(x, y, z).multiply(Matrix4.scale(radius)));
            parameter("shaders", shaderName);
            instance(name + ".instance", name);
        }
    }

    @Override
    public void print(Module m, PrintLevel level, String s) {
        if (level == PrintLevel.ERROR) {
            throw new RuntimeException(s);
        }
    }

    @Override
    public void taskStart(String s, int min, int max) {}

    @Override
    public void taskStop() {}

    @Override
    public void taskUpdate(int current) {}

    @Override
    public void imageBegin(int w, int h, int bucketSize) {}

    @Override
    public void imageEnd() {}

    @Override
    public void imageFill(int x, int y, int w, int h, Color c) {}

    @Override
    public void imagePrepare(int x, int y, int w, int h, int id) {}

    @Override
    public void imageUpdate(int x, int y, int w, int h, Color[] data) {
        for (int j = 0, index = 0; j < h; j++, y++) {
            for (int i = 0, offset = x + resolution * (resolution - 1 - y); i < w; i++, index++, offset++) {
                linearImage[offset] = data[index].copy();
            }
        }
    }
}
