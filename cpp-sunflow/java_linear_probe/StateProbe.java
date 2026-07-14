import org.sunflow.SunflowAPI;
import org.sunflow.core.LightSample;
import org.sunflow.core.Ray;
import org.sunflow.core.ShadingState;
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
import org.sunflow.math.QMC;
import org.sunflow.math.Vector3;
import org.sunflow.system.UI;
import org.sunflow.system.UserInterface;
import org.sunflow.system.UI.Module;
import org.sunflow.system.UI.PrintLevel;
import java.lang.reflect.Field;

public class StateProbe implements UserInterface {
    private final int resolution;
    private final int threads;

    public StateProbe(int resolution, int threads) {
        this.resolution = resolution;
        this.threads = threads;
        UI.set(this);
    }

    public static void main(String[] args) {
        if (args.length < 5) {
            System.err.println("usage: StateProbe <x> <y> <sample_i> <rx> <ry> [resolution] [threads] [light_index light_sample]");
            System.exit(1);
        }
        int x = Integer.parseInt(args[0]);
        int y = Integer.parseInt(args[1]);
        int sampleI = Integer.parseInt(args[2]);
        float rx = Float.parseFloat(args[3]);
        float ry = Float.parseFloat(args[4]);
        int resolution = args.length > 5 ? Integer.parseInt(args[5]) : 1024;
        int threads = args.length > 6 ? Integer.parseInt(args[6]) : 1;
        Integer lightIndex = args.length > 7 ? Integer.valueOf(args[7]) : null;
        Integer lightSample = args.length > 8 ? Integer.valueOf(args[8]) : null;

        StateProbe probe = new StateProbe(resolution, threads);
        probe.run(x, y, sampleI, rx, ry, lightIndex, lightSample);
    }

    private void run(int x, int y, int sampleI, float rx, float ry,
                     Integer lightIndex, Integer lightSample) {
        BenchmarkScene scene = new BenchmarkScene();
        scene.build();
        double q0 = QMC.halton(1, sampleI);
        double q1 = QMC.halton(2, sampleI);
        double q2 = QMC.halton(3, sampleI);
        ShadingState state = scene.getRadiance(rx, ry, q1, q2, q0, sampleI);
        if (state == null || state.getInstance() == null) {
            System.out.printf("pixel (%d,%d) miss%n", x, y);
            return;
        }

        System.out.printf("pixel (%d,%d)%n", x, y);
        System.out.printf("  sample: i=%d rx=%.2f ry=%.2f%n", sampleI, rx, ry);
        System.out.printf("  primitive: %d%n", state.getPrimitiveID());
        System.out.printf("  barycentric: u=%.6f v=%.6f%n", state.getU(), state.getV());
        System.out.printf("  depths: diffuse=%d reflection=%d refraction=%d%n",
                          state.getDiffuseDepth(), state.getReflectionDepth(), state.getRefractionDepth());
        System.out.printf("  behind: %s%n", state.isBehind() ? "true" : "false");
        int lightSamples = 0;
        for (LightSample ignored : state) {
            lightSamples++;
        }
        System.out.printf("  light_samples: %d%n", lightSamples);
        if (state.getResult() != null) {
            float[] rgb = state.getResult().getRGB();
            System.out.printf("  result: %.6f, %.6f, %.6f%n", rgb[0], rgb[1], rgb[2]);
        }
        if (state.getShader() instanceof DiffuseShader && state.getNormal() != null) {
            DiffuseShader diffuse = (DiffuseShader) state.getShader();
            Color direct = new Color(0.0f);
            for (LightSample sample : state) {
                if (sample.dot(state.getNormal()) > 0.0f && sample.getDiffuseRadiance() != null) {
                    direct.madd(sample.dot(state.getNormal()), sample.getDiffuseRadiance());
                }
            }
            direct.mul(diffuse.getDiffuse(state)).mul(0.31830987f);
            float[] rgb = direct.getRGB();
            System.out.printf("  direct_diffuse: %.6f, %.6f, %.6f%n", rgb[0], rgb[1], rgb[2]);
            if (state.getResult() != null) {
                Color gi = state.getResult().copy();
                gi.sub(direct);
                float[] giRgb = gi.getRGB();
                System.out.printf("  residual_gi: %.6f, %.6f, %.6f%n", giRgb[0], giRgb[1], giRgb[2]);
            }
        }
        if (state.getPoint() != null) {
            System.out.printf("  point: %.4f, %.4f, %.4f%n",
                              state.getPoint().x, state.getPoint().y, state.getPoint().z);
        }
        if (state.getNormal() != null) {
            System.out.printf("  normal: %.6f, %.6f, %.6f%n",
                              state.getNormal().x, state.getNormal().y, state.getNormal().z);
        }
        if (state.getGeoNormal() != null) {
            System.out.printf("  geo_normal: %.6f, %.6f, %.6f%n",
                              state.getGeoNormal().x, state.getGeoNormal().y, state.getGeoNormal().z);
        }
        if (state.getUV() != null) {
            System.out.printf("  uv: %.6f, %.6f%n", state.getUV().x, state.getUV().y);
        }
        if (lightIndex != null && lightSample != null) {
            debugLightSample(state, lightIndex.intValue(), lightSample.intValue());
        }
    }

    private void debugLightSample(ShadingState state, int lightIndex, int sampleIndex) {
        final Point3[] lightPoints = new Point3[] {
            new Point3(-50, 239, -50),
            new Point3(50, 239, -50),
            new Point3(50, 239, 50),
            new Point3(-50, 239, 50)
        };
        final int[][] triangles = new int[][] {
            {0, 1, 2},
            {2, 3, 0}
        };
        if (lightIndex < 0 || lightIndex >= triangles.length) {
            return;
        }

        int[] tri = triangles[lightIndex];
        Point3 p0 = lightPoints[tri[0]];
        Point3 p1 = lightPoints[tri[1]];
        Point3 p2 = lightPoints[tri[2]];
        Vector3 ng = Point3.normal(p0, p1, p2);
        ng.normalize();

        Vector3 v0 = Point3.sub(p0, state.getPoint(), new Vector3());
        Vector3 v1 = Point3.sub(p1, state.getPoint(), new Vector3());
        Vector3 v2 = Point3.sub(p2, state.getPoint(), new Vector3());
        v0.normalize();
        v1.normalize();
        v2.normalize();

        float cosGamma = Vector3.dot(v2, v0);
        Vector3 h = new Vector3();
        h.x = v2.x - cosGamma * v0.x;
        h.y = v2.y - cosGamma * v0.y;
        h.z = v2.z - cosGamma * v0.z;
        float hlen = h.length();
        if (hlen <= 1.0e-6f) {
            return;
        }
        h.div(hlen);

        Vector3 n0 = Vector3.cross(v0, v1, new Vector3());
        Vector3 n1 = Vector3.cross(v1, v2, new Vector3());
        Vector3 n2 = Vector3.cross(v2, v0, new Vector3());
        float n0len = n0.length();
        float n1len = n1.length();
        float n2len = n2.length();
        if (n0len <= 1.0e-6f || n1len <= 1.0e-6f || n2len <= 1.0e-6f) {
            return;
        }
        n0.div(n0len);
        n1.div(n1len);
        n2.div(n2len);

        float c0 = org.sunflow.math.MathUtils.clamp(-Vector3.dot(n2, n0), -1.0f, 1.0f);
        float c1 = org.sunflow.math.MathUtils.clamp(-Vector3.dot(n0, n1), -1.0f, 1.0f);
        float c2 = org.sunflow.math.MathUtils.clamp(-Vector3.dot(n1, n2), -1.0f, 1.0f);
        float alpha = (float) Math.acos(c0);
        float beta = (float) Math.acos(c1);
        float gamma = (float) Math.acos(c2);
        float solidAngle = alpha + beta + gamma - (float) Math.PI;
        float cosC = org.sunflow.math.MathUtils.clamp(Vector3.dot(v0, v1), -1.0f, 1.0f);
        float sinAlpha = (float) Math.sin(alpha);
        float g = sinAlpha * cosC;
        int nSamples = state.getDiffuseDepth() > 0 ? 1 : 8;
        double rand0 = state.getRandom(sampleIndex, 0, nSamples);
        double rand1 = state.getRandom(sampleIndex, 1, nSamples);
        float phi = (float) rand0 * solidAngle - alpha + (float) Math.PI;
        float sinPhi = (float) Math.sin(phi);
        float cosPhi = (float) Math.cos(phi);
        float u = cosPhi + c0;
        float v = sinPhi - g;
        float denom = sinAlpha * (sinPhi * -v - cosPhi * u);
        float q = (-v + c0 * (cosPhi * -v + sinPhi * u)) / denom;
        float qPerp = (float) Math.sqrt(Math.max(0.0f, 1.0f - q * q));
        Vector3 sampledA = new Vector3(
            q * v0.x + qPerp * h.x,
            q * v0.y + qPerp * h.y,
            q * v0.z + qPerp * h.z
        );
        float dotB = sampledA.dot(v1.x, v1.y, v1.z);
        float z = 1.0f - (float) rand1 * (1.0f - dotB);
        float zPerp = (float) Math.sqrt(Math.max(0.0f, 1.0f - z * z));
        Vector3 axis = new Vector3(
            sampledA.x - dotB * v1.x,
            sampledA.y - dotB * v1.y,
            sampledA.z - dotB * v1.z
        );
        axis.normalize();
        Vector3 direction = new Vector3(
            z * v1.x + zPerp * axis.x,
            z * v1.y + zPerp * axis.y,
            z * v1.z + zPerp * axis.z
        );
        float dotShading = Vector3.dot(direction, state.getNormal());
        float dotGeo = Vector3.dot(direction, state.getGeoNormal());
        float dotLight = Vector3.dot(direction, ng);
        Ray shadowRay = new Ray(state.getPoint(), direction);
        IntersectResult hit = intersectTriangleKensler(shadowRay, p0, p1, p2);

        System.out.printf("  light_probe: light_index=%d primID=%d s=%d nSamples=%d%n",
                          lightIndex, lightIndex, sampleIndex, nSamples);
        System.out.printf("    randoms: %.12f, %.12f%n", rand0, rand1);
        System.out.printf("    v0: %.9f, %.9f, %.9f%n", v0.x, v0.y, v0.z);
        System.out.printf("    v1: %.9f, %.9f, %.9f%n", v1.x, v1.y, v1.z);
        System.out.printf("    v2: %.9f, %.9f, %.9f%n", v2.x, v2.y, v2.z);
        System.out.printf("    h: %.9f, %.9f, %.9f%n", h.x, h.y, h.z);
        System.out.printf("    n0: %.9f, %.9f, %.9f%n", n0.x, n0.y, n0.z);
        System.out.printf("    n1: %.9f, %.9f, %.9f%n", n1.x, n1.y, n1.z);
        System.out.printf("    n2: %.9f, %.9f, %.9f%n", n2.x, n2.y, n2.z);
        System.out.printf("    c/angles: c0=%.9f c1=%.9f c2=%.9f alpha=%.9f beta=%.9f gamma=%.9f solidAngle=%.9f%n",
                          c0, c1, c2, alpha, beta, gamma, solidAngle);
        System.out.printf("    cosC/sinAlpha/g: %.9f, %.9f, %.9f%n", cosC, sinAlpha, g);
        System.out.printf("    phi/q/qPerp: %.9f, %.9f, %.9f%n", phi, q, qPerp);
        System.out.printf("    dotB/z/zPerp: %.9f, %.9f, %.9f%n", dotB, z, zPerp);
        System.out.printf("    sampledA: %.9f, %.9f, %.9f%n", sampledA.x, sampledA.y, sampledA.z);
        System.out.printf("    axis: %.9f, %.9f, %.9f%n", axis.x, axis.y, axis.z);
        System.out.printf("    direction: %.9f, %.9f, %.9f%n", direction.x, direction.y, direction.z);
        System.out.printf("    dots: shading=%.9f geo=%.9f light=%.9f%n",
                          dotShading, dotGeo, dotLight);
        System.out.printf("    intersect: hit=%s det=%.9f t=%.9f betaRaw=%.9f gammaRaw=%.9f beta=%.9f gamma=%.12f%n",
                          hit.hit ? "true" : "false",
                          hit.det, hit.t, hit.betaRaw, hit.gammaRaw, hit.beta, hit.gamma);
    }

    private IntersectResult intersectTriangleKensler(Ray ray, Point3 p0, Point3 p1, Point3 p2) {
        IntersectResult result = new IntersectResult();
        float ax = p1.x - p0.x;
        float ay = p1.y - p0.y;
        float az = p1.z - p0.z;
        float bx = p0.x - p2.x;
        float by = p0.y - p2.y;
        float bz = p0.z - p2.z;
        float nx = ay * bz - az * by;
        float ny = az * bx - ax * bz;
        float nz = ax * by - ay * bx;
        result.det = ray.dot(nx, ny, nz);
        float invDet = 1.0f / result.det;
        float cx = p0.x - ray.ox;
        float cy = p0.y - ray.oy;
        float cz = p0.z - ray.oz;
        result.t = invDet * (nx * cx + ny * cy + nz * cz);
        if (result.t <= 0.0f) {
            return result;
        }
        float rx = cy * ray.dz - cz * ray.dy;
        float ry = cz * ray.dx - cx * ray.dz;
        float rz = cx * ray.dy - cy * ray.dx;
        result.betaRaw = rx * bx + ry * by + rz * bz;
        result.beta = invDet * result.betaRaw;
        if (result.beta < 0.0f) {
            return result;
        }
        result.gammaRaw = rx * ax + ry * ay + rz * az;
        if ((result.betaRaw + result.gammaRaw) * result.det > result.det * result.det) {
            return result;
        }
        result.gamma = invDet * result.gammaRaw;
        if (result.gamma < 0.0f) {
            return result;
        }
        result.hit = true;
        return result;
    }

    private static class IntersectResult {
        boolean hit;
        float det;
        float t;
        float betaRaw;
        float gammaRaw;
        float beta;
        float gamma;
    }

    private class BenchmarkScene extends SunflowAPI {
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

        @Override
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

        ShadingState getRadiance(float rx, float ry, double lensU, double lensV, double time, int instance) {
            render(SunflowAPI.DEFAULT_OPTIONS, new org.sunflow.core.Display() {
                public void imageBegin(int w, int h, int bucketSize) {}
                public void imagePrepare(int x, int y, int w, int h, int id) {}
                public void imageUpdate(int x, int y, int w, int h, Color[] data) {}
                public void imageFill(int x, int y, int w, int h, Color c) {}
                public void imageEnd() {}
            });
            try {
                Field sceneField = SunflowAPI.class.getDeclaredField("scene");
                sceneField.setAccessible(true);
                org.sunflow.core.Scene scene = (org.sunflow.core.Scene) sceneField.get(this);
                return scene.getRadiance(new org.sunflow.core.IntersectionState(), rx, ry, lensU, lensV, time, instance);
            } catch (Exception e) {
                throw new RuntimeException(e);
            }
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
}
