import java.lang.reflect.Array;
import java.lang.reflect.Constructor;
import java.lang.reflect.Field;
import java.lang.reflect.Method;

import org.sunflow.SunflowAPI;
import org.sunflow.core.Display;
import org.sunflow.core.IntersectionState;
import org.sunflow.core.Options;
import org.sunflow.core.Scene;
import org.sunflow.core.Tesselatable;
import org.sunflow.core.camera.PinholeLens;
import org.sunflow.core.light.TriangleMeshLight;
import org.sunflow.core.primitive.Sphere;
import org.sunflow.core.primitive.TriangleMesh;
import org.sunflow.core.renderer.BucketRenderer;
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

public class AdaptiveProbe implements Display, UserInterface {
    private final int resolution;
    private final int threads;
    private Scene scene;
    private Options options;

    public AdaptiveProbe(int resolution, int threads) {
        this.resolution = resolution;
        this.threads = threads;
        UI.set(this);
    }

    public static void main(String[] args) throws Exception {
        if (args.length < 2) {
            System.err.println("usage: AdaptiveProbe <x> <y> [resolution] [threads]");
            System.exit(1);
        }
        int x = Integer.parseInt(args[0]);
        int y = Integer.parseInt(args[1]);
        int resolution = args.length > 2 ? Integer.parseInt(args[2]) : 1024;
        int threads = args.length > 3 ? Integer.parseInt(args[3]) : 1;
        AdaptiveProbe probe = new AdaptiveProbe(resolution, threads);
        probe.initialize();
        probe.probe(x, y);
    }

    private void initialize() {
        BenchmarkScene benchmarkScene = new BenchmarkScene();
        benchmarkScene.buildAndRender();
        scene = benchmarkScene.getSceneReflective();
        options = benchmarkScene.getOptionsReflective();
    }

    private void probe(int x, int y) throws Exception {
        BucketRenderer renderer = new BucketRenderer();
        renderer.prepare(options, scene, resolution, resolution);

        Field bucketSizeField = getField(BucketRenderer.class, "bucketSize");
        Field subPixelSizeField = getField(BucketRenderer.class, "subPixelSize");
        Field maxStepSizeField = getField(BucketRenderer.class, "maxStepSize");
        Field minStepSizeField = getField(BucketRenderer.class, "minStepSize");
        Field fsField = getField(BucketRenderer.class, "fs");
        Field threshField = getField(BucketRenderer.class, "thresh");
        Field sigmaField = getField(BucketRenderer.class, "sigma");

        int bucketSize = bucketSizeField.getInt(renderer);
        int subPixelSize = subPixelSizeField.getInt(renderer);
        int maxStepSize = maxStepSizeField.getInt(renderer);
        int minStepSize = minStepSizeField.getInt(renderer);
        int fs = fsField.getInt(renderer);
        float thresh = threshField.getFloat(renderer);
        int[] sigma = (int[]) sigmaField.get(renderer);

        int px = clamp(x, 0, resolution - 1);
        int py = clamp(y, 0, resolution - 1);
        int displayY = (resolution - 1) - py;
        int bx = px / bucketSize;
        int by = displayY / bucketSize;

        int x0 = bx * bucketSize;
        int y0 = by * bucketSize;
        int bw = Math.min(bucketSize, resolution - x0);
        int bh = Math.min(bucketSize, resolution - y0);
        int sx0 = x0 * subPixelSize - fs;
        int sy0 = y0 * subPixelSize - fs;
        int sw = bw * subPixelSize + fs * 2;
        int sh = bh * subPixelSize + fs * 2;
        sw = (sw + (maxStepSize - 1)) & (~(maxStepSize - 1));
        sh = (sh + (maxStepSize - 1)) & (~(maxStepSize - 1));
        if (maxStepSize > 1) {
            sw++;
            sh++;
        }

        Class<?> sampleClass = Class.forName("org.sunflow.core.renderer.BucketRenderer$ImageSample");
        Constructor<?> sampleCtor = sampleClass.getDeclaredConstructor(float.class, float.class, int.class);
        sampleCtor.setAccessible(true);
        Object samples = Array.newInstance(sampleClass, sw * sh);

        Method refineSamples = BucketRenderer.class.getDeclaredMethod(
            "refineSamples", samples.getClass(), int.class, int.class, int.class, int.class, float.class, IntersectionState.class);
        refineSamples.setAccessible(true);
        Method computeSubPixel = BucketRenderer.class.getDeclaredMethod(
            "computeSubPixel", sampleClass, IntersectionState.class);
        computeSubPixel.setAccessible(true);
        Method processedMethod = sampleClass.getDeclaredMethod("processed");
        Method sampledMethod = sampleClass.getDeclaredMethod("sampled");
        processedMethod.setAccessible(true);
        sampledMethod.setAccessible(true);
        Field cField = getField(sampleClass, "c");
        Field rxField = getField(sampleClass, "rx");
        Field ryField = getField(sampleClass, "ry");
        Field iField = getField(sampleClass, "i");

        float invSubPixelSize = 1.0f / subPixelSize;
        int mask = sigma.length - 1;
        for (int yIndex = 0, index = 0; yIndex < sh; yIndex++) {
            for (int xIndex = 0; xIndex < sw; xIndex++, index++) {
                int sx = sx0 + xIndex;
                int sy = sy0 + yIndex;
                int j = sx & mask;
                int k = sy & mask;
                int instance = j * sigma.length + sigma[k];
                float dx = 0.5f;
                float dy = 0.5f;
                float rx = (sx + dx) * invSubPixelSize;
                float ry = resolution - ((sy + dy) * invSubPixelSize) - 1.0f;
                Array.set(samples, index, sampleCtor.newInstance(rx, ry, instance));
            }
        }

        IntersectionState istate = new IntersectionState();
        for (int sx = 0; sx < sw - 1; sx += maxStepSize) {
            for (int sy = 0; sy < sh - 1; sy += maxStepSize) {
                refineSamples.invoke(renderer, samples, sw, sx, sy, maxStepSize, thresh, istate);
            }
        }

        int localX = px - x0;
        int localY = displayY - y0;
        int sampled = 0;
        int interpolated = 0;
        int processed = 0;
        System.out.printf("pixel (%d,%d)%n", px, py);
        System.out.printf("  bucket: (%d,%d) origin=(%d,%d) size=%dx%d%n", bx, by, x0, y0, bw, bh);
        System.out.printf("  subpixel: size=%d fs=%d sample_grid=%dx%d min_step=%d max_step=%d%n",
                          subPixelSize, fs, sw, sh, minStepSize, maxStepSize);
        for (int j = -fs, sy = localY * subPixelSize; j <= fs; ++j, ++sy) {
            for (int i = -fs, sx = localX * subPixelSize; i <= fs; ++i, ++sx) {
                Object sample = Array.get(samples, sx + sy * sw);
                boolean isProcessed = (Boolean) processedMethod.invoke(sample);
                boolean isSampled = (Boolean) sampledMethod.invoke(sample);
                if (isProcessed) {
                    processed++;
                }
                if (isSampled) {
                    sampled++;
                } else if (isProcessed) {
                    interpolated++;
                }
            }
        }
        System.out.printf("  contributors: processed=%d sampled=%d interpolated=%d%n",
                          processed, sampled, interpolated);
        for (int j = -fs, sy = localY * subPixelSize; j <= fs; ++j, ++sy) {
            for (int i = -fs, sx = localX * subPixelSize; i <= fs; ++i, ++sx) {
                Object sample = Array.get(samples, sx + sy * sw);
                boolean isSampled = (Boolean) sampledMethod.invoke(sample);
                Color c = (Color) cField.get(sample);
                System.out.printf("    local(%+d,%+d): sampled=%s i=%d rx=%.3f ry=%.3f rgb=(%.6f,%.6f,%.6f)%n",
                                  i, j, isSampled, iField.getInt(sample), rxField.getFloat(sample),
                                  ryField.getFloat(sample), c.getRGB()[0], c.getRGB()[1], c.getRGB()[2]);
            }
        }

        IntersectionState directIstate = new IntersectionState();
        for (int j = -fs, sy = localY * subPixelSize; j <= fs; ++j, ++sy) {
            for (int i = -fs, sx = localX * subPixelSize; i <= fs; ++i, ++sx) {
                Object sample = Array.get(samples, sx + sy * sw);
                if (!((Boolean) sampledMethod.invoke(sample))) {
                    computeSubPixel.invoke(renderer, sample, directIstate);
                }
            }
        }
    }

    private static Field getField(Class<?> type, String name) throws Exception {
        Field field = type.getDeclaredField(name);
        field.setAccessible(true);
        return field;
    }

    private static int clamp(int value, int minValue, int maxValue) {
        return Math.max(minValue, Math.min(maxValue, value));
    }

    private class BenchmarkScene extends SunflowAPI {
        void buildAndRender() {
            build();
            render(SunflowAPI.DEFAULT_OPTIONS, AdaptiveProbe.this);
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

        Scene getSceneReflective() {
            try {
                Field field = SunflowAPI.class.getDeclaredField("scene");
                field.setAccessible(true);
                return (Scene) field.get(this);
            } catch (Exception e) {
                throw new RuntimeException(e);
            }
        }

        Options getOptionsReflective() {
            try {
                Method method = SunflowAPI.class.getDeclaredMethod("lookupOptions", String.class);
                method.setAccessible(true);
                return (Options) method.invoke(this, SunflowAPI.DEFAULT_OPTIONS);
            } catch (Exception e) {
                throw new RuntimeException(e);
            }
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
    public void imageUpdate(int x, int y, int w, int h, Color[] data) {}
}
