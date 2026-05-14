import java.io.*;

/**
 * JavaSunflow - Complete Whitted ray tracer matching the C sunflow implementation.
 *
 * Key difference from C: Vec3, Ray, HitRecord are heap-allocated objects in Java.
 * Every {@code new} of these types counts as an allocation for GC analysis.
 *
 * Usage: java JavaSunflow <width> <height> <output.ppm> [stats.json] [shadow_samples] [max_depth]
 */
public class JavaSunflow {

    // ── Allocation tracking ────────────────────────────────────────────
    static long totalAllocs = 0;
    static long totalBytes = 0;

    // ── Workload counters ──────────────────────────────────────────────
    static long wlRaysCast = 0;
    static long wlRayTriangleTests = 0;
    static long wlRaySphereTests = 0;
    static long wlPixelsShaded = 0;
    static long wlBvhNodesTraversed = 0;

    // Estimated object sizes (header + fields, 64-bit JVM no compressed oops)
    static final int VEC3_SIZE = 28;      // 16 header + 3*4 floats
    static final int RAY_SIZE = 48;       // 16 header + 2 Vec3 refs(16) + 2 floats(8) + padding
    static final int HITRECORD_SIZE = 40; // 16 header + float + 2 Vec3 refs + int + boolean

    static void trackAlloc(int size) {
        totalAllocs++;
        totalBytes += size;
    }

    // ── Vec3 ───────────────────────────────────────────────────────────

    static final class Vec3 {
        float x, y, z;

        Vec3(float x, float y, float z) {
            this.x = x;
            this.y = y;
            this.z = z;
            trackAlloc(VEC3_SIZE);
        }

        // Copy constructor
        Vec3(Vec3 o) {
            this.x = o.x;
            this.y = o.y;
            this.z = o.z;
            trackAlloc(VEC3_SIZE);
        }
    }

    static Vec3 vec3(float x, float y, float z) {
        return new Vec3(x, y, z);
    }

    static Vec3 vec3_add(Vec3 a, Vec3 b) {
        return new Vec3(a.x + b.x, a.y + b.y, a.z + b.z);
    }

    static Vec3 vec3_sub(Vec3 a, Vec3 b) {
        return new Vec3(a.x - b.x, a.y - b.y, a.z - b.z);
    }

    static Vec3 vec3_mul(Vec3 a, Vec3 b) {
        return new Vec3(a.x * b.x, a.y * b.y, a.z * b.z);
    }

    static Vec3 vec3_scale(Vec3 v, float s) {
        return new Vec3(v.x * s, v.y * s, v.z * s);
    }

    static float vec3_dot(Vec3 a, Vec3 b) {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    static Vec3 vec3_cross(Vec3 a, Vec3 b) {
        return new Vec3(a.y * b.z - a.z * b.y,
                        a.z * b.x - a.x * b.z,
                        a.x * b.y - a.y * b.x);
    }

    static float vec3_length(Vec3 v) {
        return (float) Math.sqrt(vec3_dot(v, v));
    }

    static Vec3 vec3_normalize(Vec3 v) {
        float len = vec3_length(v);
        return len > 1e-8f ? vec3_scale(v, 1.0f / len) : new Vec3(v);
    }

    static Vec3 vec3_neg(Vec3 v) {
        return new Vec3(-v.x, -v.y, -v.z);
    }

    static Vec3 vec3_reflect(Vec3 v, Vec3 n) {
        return vec3_sub(v, vec3_scale(n, 2.0f * vec3_dot(v, n)));
    }

    static float clampf(float x, float lo, float hi) {
        return x < lo ? lo : (x > hi ? hi : x);
    }

    static Vec3 vec3_clamp(Vec3 v, float lo, float hi) {
        return new Vec3(clampf(v.x, lo, hi), clampf(v.y, lo, hi), clampf(v.z, lo, hi));
    }

    static Vec3 vec3_min(Vec3 a, Vec3 b) {
        return new Vec3(Math.min(a.x, b.x), Math.min(a.y, b.y), Math.min(a.z, b.z));
    }

    static Vec3 vec3_max(Vec3 a, Vec3 b) {
        return new Vec3(Math.max(a.x, b.x), Math.max(a.y, b.y), Math.max(a.z, b.z));
    }

    // ── Ray ────────────────────────────────────────────────────────────

    static final class Ray {
        Vec3 origin, dir;
        float tmin, tmax;

        Ray(Vec3 origin, Vec3 dir, float tmin, float tmax) {
            this.origin = origin;
            this.dir = dir;
            this.tmin = tmin;
            this.tmax = tmax;
            trackAlloc(RAY_SIZE);
        }
    }

    // ── AABB ───────────────────────────────────────────────────────────

    static final class AABB {
        Vec3 min, max;

        AABB(Vec3 min, Vec3 max) {
            this.min = min;
            this.max = max;
        }
    }

    // ── Triangle ───────────────────────────────────────────────────────

    static final class Triangle {
        Vec3 v0, v1, v2;
        Vec3 n0, n1, n2;

        Triangle(Vec3 v0, Vec3 v1, Vec3 v2, Vec3 n0, Vec3 n1, Vec3 n2) {
            this.v0 = v0; this.v1 = v1; this.v2 = v2;
            this.n0 = n0; this.n1 = n1; this.n2 = n2;
        }
    }

    // ── Sphere ─────────────────────────────────────────────────────────

    static final class Sphere {
        Vec3 center;
        float radius;
        int materialId;

        Sphere(Vec3 center, float radius, int materialId) {
            this.center = center;
            this.radius = radius;
            this.materialId = materialId;
        }
    }

    // ── Material ───────────────────────────────────────────────────────

    static final class Material {
        Vec3 diffuse, specular;
        float shininess;
        float reflectivity;
        float transparency;
        float ior;

        Material(Vec3 diffuse, Vec3 specular, float shininess,
                 float reflectivity, float transparency, float ior) {
            this.diffuse = diffuse;
            this.specular = specular;
            this.shininess = shininess;
            this.reflectivity = reflectivity;
            this.transparency = transparency;
            this.ior = ior;
        }
    }

    // ── BVH Node ───────────────────────────────────────────────────────

    static final class BVHNode {
        AABB bbox;
        int left, right;
        int triStart, triCount;
    }

    // ── HitRecord ──────────────────────────────────────────────────────

    static final class HitRecord {
        float t;
        Vec3 normal;
        Vec3 point;
        int materialId;
        boolean hit;

        HitRecord() {
            trackAlloc(HITRECORD_SIZE);
        }
    }

    // ── Scene ──────────────────────────────────────────────────────────

    static Triangle[] triangles;
    static int numTriangles;
    static int[] triMaterials;
    static Sphere[] spheres;
    static int numSpheres;
    static BVHNode[] nodes;
    static int numNodes;
    static int nodeCapacity;
    static Material[] materials;
    static Vec3 lightPos;
    static Vec3 lightEmission;
    static float lightSize;
    static int[] triIndices;

    // ── Camera ─────────────────────────────────────────────────────────

    static Vec3 camPos, camDir, camUp, camRight;
    static float camFov;
    static int maxDepth;
    static int shadowSamples;

    // ── Utah Teapot Data ───────────────────────────────────────────────

    static final int TEAPOT_NUM_PATCHES = 32;

    static final float[][] cp = {
        { 1.4000f, 2.4000f, 0.0000f}, { 1.4000f, 2.4000f,-0.7840f}, { 0.7840f, 2.4000f,-1.4000f},
        { 0.0000f, 2.4000f,-1.4000f}, { 1.3375f, 2.5312f, 0.0000f}, { 1.3375f, 2.5312f,-0.7490f},
        { 0.7490f, 2.5312f,-1.3375f}, { 0.0000f, 2.5312f,-1.3375f}, { 1.4375f, 2.5312f, 0.0000f},
        { 1.4375f, 2.5312f,-0.8050f}, { 0.8050f, 2.5312f,-1.4375f}, { 0.0000f, 2.5312f,-1.4375f},
        { 1.5000f, 2.4000f, 0.0000f}, { 1.5000f, 2.4000f,-0.8400f}, { 0.8400f, 2.4000f,-1.5000f},
        { 0.0000f, 2.4000f,-1.5000f}, { 1.7500f, 1.8750f, 0.0000f}, { 1.7500f, 1.8750f,-0.9800f},
        { 0.9800f, 1.8750f,-1.7500f}, { 0.0000f, 1.8750f,-1.7500f}, { 2.0000f, 1.3500f, 0.0000f},
        { 2.0000f, 1.3500f,-1.1200f}, { 1.1200f, 1.3500f,-2.0000f}, { 0.0000f, 1.3500f,-2.0000f},
        { 2.0000f, 0.9000f, 0.0000f}, { 2.0000f, 0.9000f,-1.1200f}, { 1.1200f, 0.9000f,-2.0000f},
        { 0.0000f, 0.9000f,-2.0000f}, {-2.0000f, 0.9000f, 0.0000f}, { 2.0000f, 0.4500f, 0.0000f},
        { 2.0000f, 0.4500f,-1.1200f}, { 1.1200f, 0.4500f,-2.0000f}, { 0.0000f, 0.4500f,-2.0000f},
        { 1.5000f, 0.2250f, 0.0000f}, { 1.5000f, 0.2250f,-0.8400f}, { 0.8400f, 0.2250f,-1.5000f},
        { 0.0000f, 0.2250f,-1.5000f}, { 1.5000f, 0.1500f, 0.0000f}, { 1.5000f, 0.1500f,-0.8400f},
        { 0.8400f, 0.1500f,-1.5000f}, { 0.0000f, 0.1500f,-1.5000f}, {-1.6000f, 2.0250f, 0.0000f},
        {-1.6000f, 2.0250f, 0.3000f}, {-1.5000f, 2.2500f, 0.3000f}, {-1.5000f, 2.2500f, 0.0000f},
        {-2.3000f, 2.0250f, 0.0000f}, {-2.3000f, 2.0250f, 0.3000f}, {-2.5000f, 2.2500f, 0.3000f},
        {-2.5000f, 2.2500f, 0.0000f}, {-2.7000f, 2.0250f, 0.0000f}, {-2.7000f, 2.0250f, 0.3000f},
        {-3.0000f, 2.2500f, 0.3000f}, {-3.0000f, 2.2500f, 0.0000f}, {-2.7000f, 2.0250f, 0.0000f},
        {-2.7000f, 2.0250f,-0.3000f}, {-3.0000f, 2.2500f,-0.3000f}, {-3.0000f, 2.2500f, 0.0000f},
        {-2.3000f, 2.0250f, 0.0000f}, {-2.3000f, 2.0250f,-0.3000f}, {-2.5000f, 2.2500f,-0.3000f},
        {-2.5000f, 2.2500f, 0.0000f}, {-1.6000f, 2.0250f, 0.0000f}, {-1.6000f, 2.0250f,-0.3000f},
        {-1.5000f, 2.2500f,-0.3000f}, {-1.5000f, 2.2500f, 0.0000f}, { 1.5000f, 2.4000f, 0.0000f},
        { 1.5000f, 2.4000f,-0.8400f}, { 0.8400f, 2.4000f,-1.5000f}, { 0.0000f, 2.4000f,-1.5000f},
        { 1.7500f, 1.8750f, 0.0000f}, { 1.7500f, 1.8750f,-0.9800f}, { 0.9800f, 1.8750f,-1.7500f},
        { 0.0000f, 1.8750f,-1.7500f}, { 2.0000f, 1.3500f, 0.0000f}, { 2.0000f, 1.3500f,-1.1200f},
        { 1.1200f, 1.3500f,-2.0000f}, { 0.0000f, 1.3500f,-2.0000f}, { 2.0000f, 0.9000f, 0.0000f},
        { 2.0000f, 0.9000f,-1.1200f}, { 1.1200f, 0.9000f,-2.0000f}, { 0.0000f, 0.9000f,-2.0000f},
        { 0.0000f, 2.4000f,-1.5000f}, {-0.8400f, 2.4000f,-1.5000f}, {-1.5000f, 2.4000f,-0.8400f},
        {-1.5000f, 2.4000f, 0.0000f}, { 0.0000f, 1.8750f,-1.7500f}, {-0.9800f, 1.8750f,-1.7500f},
        {-1.7500f, 1.8750f,-0.9800f}, {-1.7500f, 1.8750f, 0.0000f}, { 0.0000f, 1.3500f,-2.0000f},
        {-1.1200f, 1.3500f,-2.0000f}, {-2.0000f, 1.3500f,-1.1200f}, {-2.0000f, 1.3500f, 0.0000f},
        { 0.0000f, 0.9000f,-2.0000f}, {-1.1200f, 0.9000f,-2.0000f}, {-2.0000f, 0.9000f,-1.1200f},
        {-2.0000f, 0.9000f, 0.0000f}, {-1.5000f, 2.4000f, 0.0000f}, {-1.5000f, 2.4000f, 0.8400f},
        {-0.8400f, 2.4000f, 1.5000f}, { 0.0000f, 2.4000f, 1.5000f}, {-1.7500f, 1.8750f, 0.0000f},
        {-1.7500f, 1.8750f, 0.9800f}, {-0.9800f, 1.8750f, 1.7500f}, { 0.0000f, 1.8750f, 1.7500f},
        {-2.0000f, 1.3500f, 0.0000f}, {-2.0000f, 1.3500f, 1.1200f}, {-1.1200f, 1.3500f, 2.0000f},
        { 0.0000f, 1.3500f, 2.0000f}, {-2.0000f, 0.9000f, 0.0000f}, {-2.0000f, 0.9000f, 1.1200f},
        {-1.1200f, 0.9000f, 2.0000f}, { 0.0000f, 0.9000f, 2.0000f}, { 0.0000f, 2.4000f, 1.5000f},
        { 0.8400f, 2.4000f, 1.5000f}, { 1.5000f, 2.4000f, 0.8400f}, { 1.5000f, 2.4000f, 0.0000f},
        { 0.0000f, 1.8750f, 1.7500f}, { 0.9800f, 1.8750f, 1.7500f}, { 1.7500f, 1.8750f, 0.9800f},
        { 1.7500f, 1.8750f, 0.0000f}, { 0.0000f, 1.3500f, 2.0000f}, { 1.1200f, 1.3500f, 2.0000f},
        { 2.0000f, 1.3500f, 1.1200f}, { 2.0000f, 1.3500f, 0.0000f}, { 0.0000f, 0.9000f, 2.0000f},
        { 1.1200f, 0.9000f, 2.0000f}, { 2.0000f, 0.9000f, 1.1200f}, { 2.0000f, 0.9000f, 0.0000f},
        { 2.0000f, 0.4500f, 0.0000f}, { 2.0000f, 0.4500f, 1.1200f}, { 1.1200f, 0.4500f, 2.0000f},
        { 0.0000f, 0.4500f, 2.0000f}, { 1.5000f, 0.2250f, 0.0000f}, { 1.5000f, 0.2250f, 0.8400f},
        { 0.8400f, 0.2250f, 1.5000f}, { 0.0000f, 0.2250f, 1.5000f}, { 1.5000f, 0.1500f, 0.0000f},
        { 1.5000f, 0.1500f, 0.8400f}, { 0.8400f, 0.1500f, 1.5000f}, { 0.0000f, 0.1500f, 1.5000f},
        { 0.0000f, 0.4500f, 2.0000f}, {-1.1200f, 0.4500f, 2.0000f}, {-2.0000f, 0.4500f, 1.1200f},
        {-2.0000f, 0.4500f, 0.0000f}, { 0.0000f, 0.2250f, 1.5000f}, {-0.8400f, 0.2250f, 1.5000f},
        {-1.5000f, 0.2250f, 0.8400f}, {-1.5000f, 0.2250f, 0.0000f}, { 0.0000f, 0.1500f, 1.5000f},
        {-0.8400f, 0.1500f, 1.5000f}, {-1.5000f, 0.1500f, 0.8400f}, {-1.5000f, 0.1500f, 0.0000f},
        {-2.0000f, 0.4500f, 0.0000f}, {-2.0000f, 0.4500f,-1.1200f}, {-1.1200f, 0.4500f,-2.0000f},
        { 0.0000f, 0.4500f,-2.0000f}, {-1.5000f, 0.2250f, 0.0000f}, {-1.5000f, 0.2250f,-0.8400f},
        {-0.8400f, 0.2250f,-1.5000f}, { 0.0000f, 0.2250f,-1.5000f}, {-1.5000f, 0.1500f, 0.0000f},
        {-1.5000f, 0.1500f,-0.8400f}, {-0.8400f, 0.1500f,-1.5000f}, { 0.0000f, 0.1500f,-1.5000f},
        { 0.0000f, 0.4500f,-2.0000f}, { 1.1200f, 0.4500f,-2.0000f}, { 2.0000f, 0.4500f,-1.1200f},
        { 2.0000f, 0.4500f, 0.0000f}, { 0.0000f, 0.2250f,-1.5000f}, { 0.8400f, 0.2250f,-1.5000f},
        { 1.5000f, 0.2250f,-0.8400f}, { 1.5000f, 0.2250f, 0.0000f}, { 0.0000f, 0.1500f,-1.5000f},
        { 0.8400f, 0.1500f,-1.5000f}, { 1.5000f, 0.1500f,-0.8400f}, { 1.5000f, 0.1500f, 0.0000f},
        {-1.6000f, 1.8750f, 0.0000f}, {-1.6000f, 1.8750f, 0.3000f}, {-1.5000f, 2.1000f, 0.3000f},
        {-1.5000f, 2.1000f, 0.0000f}, {-2.3000f, 1.8750f, 0.0000f}, {-2.3000f, 1.8750f, 0.3000f},
        {-2.5000f, 2.1000f, 0.3000f}, {-2.5000f, 2.1000f, 0.0000f}, {-2.7000f, 1.8750f, 0.0000f},
        {-2.7000f, 1.8750f, 0.3000f}, {-3.0000f, 2.1000f, 0.3000f}, {-3.0000f, 2.1000f, 0.0000f},
        {-2.7000f, 1.8750f, 0.0000f}, {-2.7000f, 1.8750f,-0.3000f}, {-3.0000f, 2.1000f,-0.3000f},
        {-3.0000f, 2.1000f, 0.0000f}, {-2.3000f, 1.8750f, 0.0000f}, {-2.3000f, 1.8750f,-0.3000f},
        {-2.5000f, 2.1000f,-0.3000f}, {-2.5000f, 2.1000f, 0.0000f}, {-1.6000f, 1.8750f, 0.0000f},
        {-1.6000f, 1.8750f,-0.3000f}, {-1.5000f, 2.1000f,-0.3000f}, {-1.5000f, 2.1000f, 0.0000f},
        { 0.0000f, 3.1500f, 0.0000f}, { 0.0000f, 3.1500f, 0.0000f}, { 0.0000f, 3.1500f, 0.0000f},
        { 0.0000f, 3.1500f, 0.0000f}, { 0.8000f, 3.1500f, 0.0000f}, { 0.8000f, 3.1500f,-0.4500f},
        { 0.4500f, 3.1500f,-0.8000f}, { 0.0000f, 3.1500f,-0.8000f}, { 0.0000f, 2.8500f, 0.0000f},
        { 0.0000f, 2.8500f, 0.0000f}, { 0.0000f, 2.8500f, 0.0000f}, { 0.0000f, 2.8500f, 0.0000f},
        { 0.2000f, 2.7000f, 0.0000f}, { 0.2000f, 2.7000f,-0.1120f}, { 0.1120f, 2.7000f,-0.2000f},
        { 0.0000f, 2.7000f,-0.2000f}, { 0.0000f, 3.1500f,-0.8000f}, {-0.4500f, 3.1500f,-0.8000f},
        {-0.8000f, 3.1500f,-0.4500f}, {-0.8000f, 3.1500f, 0.0000f}, { 0.0000f, 2.7000f,-0.2000f},
        {-0.1120f, 2.7000f,-0.2000f}, {-0.2000f, 2.7000f,-0.1120f}, {-0.2000f, 2.7000f, 0.0000f},
        {-0.8000f, 3.1500f, 0.0000f}, {-0.8000f, 3.1500f, 0.4500f}, {-0.4500f, 3.1500f, 0.8000f},
        { 0.0000f, 3.1500f, 0.8000f}, {-0.2000f, 2.7000f, 0.0000f}, {-0.2000f, 2.7000f, 0.1120f},
        {-0.1120f, 2.7000f, 0.2000f}, { 0.0000f, 2.7000f, 0.2000f}, { 0.0000f, 3.1500f, 0.8000f},
        { 0.4500f, 3.1500f, 0.8000f}, { 0.8000f, 3.1500f, 0.4500f}, { 0.8000f, 3.1500f, 0.0000f},
        { 0.0000f, 2.7000f, 0.2000f}, { 0.1120f, 2.7000f, 0.2000f}, { 0.2000f, 2.7000f, 0.1120f},
        { 0.2000f, 2.7000f, 0.0000f},
    };

    static final int[][] patchIdx = {
        {  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15},
        { 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27},
        { 24, 25, 26, 27, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40},
        { 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80},
        { 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95},
        { 95, 96, 97, 98, 99,100,101,102,103,104,105,106,107,108,109,110},
        {110,111,112,113,114,115,116,117,118,119,120,121,122,123,124,125},
        {125,126,127,128,129,130,131,132,133,134,135,136,137,138,139,140},
        {140,141,142,143,144,145,146,147,148,149,150,151,152,153,154,155},
        {155,156,157,158,159,160,161,162,163,164,165,166,167,168,169,170},
        {170,171,172,173,174,175,176,177,178,179,180,181,182,183,184,185},
        { 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56},
        { 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 41, 42, 43, 44},
        {186,187,188,189,190,191,192,193,194,195,196,197,198,199,200,201},
        {198,199,200,201,202,203,204,205,206,207,208,209,186,187,188,189},
        {210,210,210,210,211,212,213,214,215,215,215,215,216,217,218,219},
        {214,220,221,222,215,215,215,215,219,223,224,225,210,210,210,210},
        {222,226,227,228,215,215,215,215,225,229,230,231,210,210,210,210},
        {228,232,233,211,215,215,215,215,231,234,235,216,210,210,210,210},
        {  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15},
        { 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27},
        { 24, 25, 26, 27, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40},
        { 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80},
        { 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95},
        { 95, 96, 97, 98, 99,100,101,102,103,104,105,106,107,108,109,110},
        {110,111,112,113,114,115,116,117,118,119,120,121,122,123,124,125},
        {125,126,127,128,129,130,131,132,133,134,135,136,137,138,139,140},
        {140,141,142,143,144,145,146,147,148,149,150,151,152,153,154,155},
        {155,156,157,158,159,160,161,162,163,164,165,166,167,168,169,170},
        {170,171,172,173,174,175,176,177,178,179,180,181,182,183,184,185},
        { 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56},
        { 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 41, 42, 43, 44},
    };

    // ── Bezier Evaluation ──────────────────────────────────────────────

    static Vec3 bezierEval(Vec3[][] ctrl, float u, float v) {
        float u2 = u * u, u3 = u2 * u, mu = 1.0f - u, mu2 = mu * mu, mu3 = mu2 * mu;
        float v2 = v * v, v3 = v2 * v, mv = 1.0f - v, mv2 = mv * mv, mv3 = mv2 * mv;
        float[] bu = {mu3, 3 * mu2 * u, 3 * mu * u2, u3};
        float[] bv = {mv3, 3 * mv2 * v, 3 * mv * v2, v3};

        float rx = 0, ry = 0, rz = 0;
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++) {
                float w = bu[i] * bv[j];
                rx += w * ctrl[i][j].x;
                ry += w * ctrl[i][j].y;
                rz += w * ctrl[i][j].z;
            }
        return vec3(rx, ry, rz);
    }

    static Vec3 bezierNormal(Vec3[][] ctrl, float u, float v) {
        float mu = 1.0f - u, mv = 1.0f - v;
        float[] dbu = {-3 * mu * mu, 3 * mu * (mu - 2 * u), 3 * u * (2 * mu - u), 3 * u * u};
        float v2 = v * v, v3 = v2 * v, mv2 = mv * mv, mv3 = mv2 * mv;
        float[] bv = {mv3, 3 * mv2 * v, 3 * mv * v2, v3};

        float dux = 0, duy = 0, duz = 0;
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++) {
                float w = dbu[i] * bv[j];
                dux += w * ctrl[i][j].x;
                duy += w * ctrl[i][j].y;
                duz += w * ctrl[i][j].z;
            }

        float u2 = u * u, u3 = u2 * u, mu2 = mu * mu, mu3 = mu2 * mu;
        float[] bu = {mu3, 3 * mu2 * u, 3 * mu * u2, u3};
        float[] dbv = {-3 * mv * mv, 3 * mv * (mv - 2 * v), 3 * v * (2 * mv - v), 3 * v * v};

        float dvx = 0, dvy = 0, dvz = 0;
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++) {
                float w = bu[i] * dbv[j];
                dvx += w * ctrl[i][j].x;
                dvy += w * ctrl[i][j].y;
                dvz += w * ctrl[i][j].z;
            }

        Vec3 du = vec3(dux, duy, duz);
        Vec3 dv = vec3(dvx, dvy, dvz);
        return vec3_normalize(vec3_cross(du, dv));
    }

    static Triangle[] tessellateTeapot(int resolution, Vec3 offset, float scale) {
        int trisPerPatch = 2 * resolution * resolution;
        int totalTris = TEAPOT_NUM_PATCHES * trisPerPatch;
        Triangle[] tris = new Triangle[totalTris];
        int idx = 0;

        for (int p = 0; p < TEAPOT_NUM_PATCHES; p++) {
            Vec3[][] ctrl = new Vec3[4][4];
            for (int i = 0; i < 4; i++)
                for (int j = 0; j < 4; j++) {
                    int ci = patchIdx[p][i * 4 + j];
                    ctrl[i][j] = vec3(
                        cp[ci][0] * scale + offset.x,
                        cp[ci][1] * scale + offset.y,
                        cp[ci][2] * scale + offset.z
                    );
                }

            float step = 1.0f / (float) resolution;
            for (int i = 0; i < resolution; i++) {
                for (int j = 0; j < resolution; j++) {
                    float u0 = i * step, u1 = (i + 1) * step;
                    float v0 = j * step, v1 = (j + 1) * step;

                    Vec3 p00 = bezierEval(ctrl, u0, v0);
                    Vec3 p10 = bezierEval(ctrl, u1, v0);
                    Vec3 p01 = bezierEval(ctrl, u0, v1);
                    Vec3 p11 = bezierEval(ctrl, u1, v1);

                    Vec3 n00 = bezierNormal(ctrl, u0, v0);
                    Vec3 n10 = bezierNormal(ctrl, u1, v0);
                    Vec3 n01 = bezierNormal(ctrl, u0, v1);
                    Vec3 n11 = bezierNormal(ctrl, u1, v1);

                    tris[idx++] = new Triangle(p00, p10, p01, n00, n10, n01);
                    tris[idx++] = new Triangle(p10, p11, p01, n10, n11, n01);
                }
            }
        }

        return tris;
    }

    // ── Scene Construction ─────────────────────────────────────────────

    static void sceneAddTriangles(Triangle[] tris, int count, int matId) {
        int oldCount = numTriangles;
        int newCount = oldCount + count;
        Triangle[] newTris = new Triangle[newCount];
        int[] newMats = new int[newCount];
        if (oldCount > 0) {
            System.arraycopy(triangles, 0, newTris, 0, oldCount);
            System.arraycopy(triMaterials, 0, newMats, 0, oldCount);
        }
        System.arraycopy(tris, 0, newTris, oldCount, count);
        for (int i = 0; i < count; i++)
            newMats[oldCount + i] = matId;
        triangles = newTris;
        triMaterials = newMats;
        numTriangles = newCount;
    }

    static void sceneAddQuad(Vec3 v0, Vec3 v1, Vec3 v2, Vec3 v3, Vec3 normal, int matId) {
        Triangle[] tris = new Triangle[2];
        tris[0] = new Triangle(v0, v1, v2, normal, normal, normal);
        tris[1] = new Triangle(v0, v2, v3, normal, normal, normal);
        sceneAddTriangles(tris, 2, matId);
    }

    static void sceneCreateCornellBox() {
        numTriangles = 0;
        triangles = new Triangle[0];
        triMaterials = new int[0];

        // Materials
        materials = new Material[6];

        // 0: White diffuse (floor, ceiling, back wall)
        materials[0] = new Material(
            vec3(0.75f, 0.75f, 0.75f), vec3(0, 0, 0), 0, 0, 0, 1);
        // 1: Red diffuse (left wall)
        materials[1] = new Material(
            vec3(0.75f, 0.15f, 0.15f), vec3(0, 0, 0), 0, 0, 0, 1);
        // 2: Green diffuse (right wall)
        materials[2] = new Material(
            vec3(0.15f, 0.75f, 0.15f), vec3(0, 0, 0), 0, 0, 0, 1);
        // 3: Shiny teapot (reflective)
        materials[3] = new Material(
            vec3(0.6f, 0.6f, 0.7f), vec3(1.0f, 1.0f, 1.0f), 64, 0.4f, 0, 1);
        // 4: Glass sphere
        materials[4] = new Material(
            vec3(0.1f, 0.1f, 0.1f), vec3(1.0f, 1.0f, 1.0f), 128, 0.1f, 0.9f, 1.5f);
        // 5: Light material (emissive)
        materials[5] = new Material(
            vec3(1, 1, 1), vec3(0, 0, 0), 0, 0, 0, 1);

        float lo = 0.0f, hi = 5.0f;

        // Floor (y=0)
        sceneAddQuad(
            vec3(lo, lo, lo), vec3(hi, lo, lo), vec3(hi, lo, hi), vec3(lo, lo, hi),
            vec3(0, 1, 0), 0);
        // Ceiling (y=5)
        sceneAddQuad(
            vec3(lo, hi, hi), vec3(hi, hi, hi), vec3(hi, hi, lo), vec3(lo, hi, lo),
            vec3(0, -1, 0), 0);
        // Back wall (z=0)
        sceneAddQuad(
            vec3(lo, lo, lo), vec3(lo, hi, lo), vec3(hi, hi, lo), vec3(hi, lo, lo),
            vec3(0, 0, 1), 0);
        // Left wall (x=0) - red
        sceneAddQuad(
            vec3(lo, lo, hi), vec3(lo, hi, hi), vec3(lo, hi, lo), vec3(lo, lo, lo),
            vec3(1, 0, 0), 1);
        // Right wall (x=5) - green
        sceneAddQuad(
            vec3(hi, lo, lo), vec3(hi, hi, lo), vec3(hi, hi, hi), vec3(hi, lo, hi),
            vec3(-1, 0, 0), 2);

        // Teapot 1: left side
        Triangle[] teapotTris = tessellateTeapot(4, vec3(1.5f, 0.0f, 2.0f), 0.4f);
        sceneAddTriangles(teapotTris, teapotTris.length, 3);

        // Teapot 2: right side
        teapotTris = tessellateTeapot(4, vec3(3.5f, 0.0f, 1.5f), 0.35f);
        sceneAddTriangles(teapotTris, teapotTris.length, 3);

        // Glass spheres
        numSpheres = 2;
        spheres = new Sphere[2];
        spheres[0] = new Sphere(vec3(1.5f, 0.8f, 3.5f), 0.6f, 4);
        spheres[1] = new Sphere(vec3(3.5f, 0.6f, 3.0f), 0.5f, 4);

        // Area light (on ceiling)
        lightPos = vec3(2.5f, 4.95f, 2.5f);
        lightEmission = vec3(15.0f, 15.0f, 15.0f);
        lightSize = 1.0f;

        // Build BVH
        bvhBuild();
    }

    // ── Ray-Triangle Intersection (Moller-Trumbore) ────────────────────

    // Return t, or -1 for miss. u_out[0], v_out[0] set on hit.
    static float rayTriangle(Ray ray, Triangle tri, float[] u_out, float[] v_out) {
        Vec3 e1 = vec3_sub(tri.v1, tri.v0);
        Vec3 e2 = vec3_sub(tri.v2, tri.v0);
        Vec3 h = vec3_cross(ray.dir, e2);
        float a = vec3_dot(e1, h);
        if (Math.abs(a) < 1e-8f) return -1;

        float f = 1.0f / a;
        Vec3 s = vec3_sub(ray.origin, tri.v0);
        float u = f * vec3_dot(s, h);
        if (u < 0.0f || u > 1.0f) return -1;

        Vec3 q = vec3_cross(s, e1);
        float v = f * vec3_dot(ray.dir, q);
        if (v < 0.0f || u + v > 1.0f) return -1;

        float t = f * vec3_dot(e2, q);
        if (t < ray.tmin || t > ray.tmax) return -1;

        u_out[0] = u;
        v_out[0] = v;
        return t;
    }

    // ── Ray-Sphere Intersection ────────────────────────────────────────

    // Returns t, or -1 for miss. normal_out set on hit.
    static float raySphere(Ray ray, Sphere sph, Vec3[] normal_out) {
        Vec3 oc = vec3_sub(ray.origin, sph.center);
        float b = vec3_dot(oc, ray.dir);
        float c = vec3_dot(oc, oc) - sph.radius * sph.radius;
        float disc = b * b - c;
        if (disc < 0.0f) return -1;

        float sq = (float) Math.sqrt(disc);
        float t = -b - sq;
        if (t < ray.tmin || t > ray.tmax) {
            t = -b + sq;
            if (t < ray.tmin || t > ray.tmax) return -1;
        }

        Vec3 p = vec3_add(ray.origin, vec3_scale(ray.dir, t));
        normal_out[0] = vec3_normalize(vec3_sub(p, sph.center));
        return t;
    }

    // ── Ray-AABB Slab Test ─────────────────────────────────────────────

    static boolean rayAABB(Ray ray, AABB box) {
        float tmin = ray.tmin, tmax = ray.tmax;

        float inv, t1, t2, tlo, thi;

        inv = 1.0f / (Math.abs(ray.dir.x) > 1e-8f ? ray.dir.x : 1e-8f);
        t1 = (box.min.x - ray.origin.x) * inv;
        t2 = (box.max.x - ray.origin.x) * inv;
        tlo = Math.min(t1, t2); thi = Math.max(t1, t2);
        tmin = Math.max(tmin, tlo); tmax = Math.min(tmax, thi);
        if (tmin > tmax) return false;

        inv = 1.0f / (Math.abs(ray.dir.y) > 1e-8f ? ray.dir.y : 1e-8f);
        t1 = (box.min.y - ray.origin.y) * inv;
        t2 = (box.max.y - ray.origin.y) * inv;
        tlo = Math.min(t1, t2); thi = Math.max(t1, t2);
        tmin = Math.max(tmin, tlo); tmax = Math.min(tmax, thi);
        if (tmin > tmax) return false;

        inv = 1.0f / (Math.abs(ray.dir.z) > 1e-8f ? ray.dir.z : 1e-8f);
        t1 = (box.min.z - ray.origin.z) * inv;
        t2 = (box.max.z - ray.origin.z) * inv;
        tlo = Math.min(t1, t2); thi = Math.max(t1, t2);
        tmin = Math.max(tmin, tlo); tmax = Math.min(tmax, thi);

        return tmin <= tmax;
    }

    // ── AABB Helpers ───────────────────────────────────────────────────

    static AABB aabbUnion(AABB a, AABB b) {
        return new AABB(vec3_min(a.min, b.min), vec3_max(a.max, b.max));
    }

    static AABB triangleAABB(Triangle tri) {
        Vec3 lo = vec3_min(vec3_min(tri.v0, tri.v1), tri.v2);
        Vec3 hi = vec3_max(vec3_max(tri.v0, tri.v1), tri.v2);
        return new AABB(lo, hi);
    }

    static Vec3 triangleCentroid(Triangle tri) {
        return vec3_scale(vec3_add(vec3_add(tri.v0, tri.v1), tri.v2), 1.0f / 3.0f);
    }

    // ── BVH Build ──────────────────────────────────────────────────────

    static int bvhAllocNode() {
        if (numNodes == nodeCapacity) {
            nodeCapacity = nodeCapacity == 0 ? 256 : nodeCapacity * 2;
            BVHNode[] newNodes = new BVHNode[nodeCapacity];
            if (numNodes > 0) {
                System.arraycopy(nodes, 0, newNodes, 0, numNodes);
            }
            nodes = newNodes;
        }
        nodes[numNodes] = new BVHNode();
        return numNodes++;
    }

    static void bvhBuildRecursive(int nodeIdx, int start, int count) {
        BVHNode node = nodes[nodeIdx];
        node.left = -1;
        node.right = -1;
        node.triStart = start;
        node.triCount = count;

        // Compute bounding box
        AABB bbox = triangleAABB(triangles[triIndices[start]]);
        for (int i = 1; i < count; i++)
            bbox = aabbUnion(bbox, triangleAABB(triangles[triIndices[start + i]]));
        node.bbox = bbox;

        if (count <= 4) return; // Leaf

        // Find longest axis
        Vec3 extent = vec3_sub(bbox.max, bbox.min);
        int axis = 0;
        if (extent.y > extent.x) axis = 1;
        if (extent.z > (axis == 0 ? extent.x : extent.y)) axis = 2;

        float mid;
        if (axis == 0) mid = (bbox.min.x + bbox.max.x) * 0.5f;
        else if (axis == 1) mid = (bbox.min.y + bbox.max.y) * 0.5f;
        else mid = (bbox.min.z + bbox.max.z) * 0.5f;

        // Partition
        int i = start, j = start + count - 1;
        while (i <= j) {
            Vec3 c = triangleCentroid(triangles[triIndices[i]]);
            float cv = (axis == 0) ? c.x : (axis == 1 ? c.y : c.z);
            if (cv < mid) {
                i++;
            } else {
                int tmp = triIndices[i];
                triIndices[i] = triIndices[j];
                triIndices[j] = tmp;
                j--;
            }
        }

        int leftCount = i - start;
        if (leftCount == 0 || leftCount == count) {
            // Degenerate midpoint split - fall back to median
            leftCount = count / 2;
        }

        int leftIdx = bvhAllocNode();
        int rightIdx = bvhAllocNode();
        // Re-fetch node (array may have been reallocated)
        node = nodes[nodeIdx];
        node.left = leftIdx;
        node.right = rightIdx;
        node.triCount = 0; // Not a leaf

        bvhBuildRecursive(leftIdx, start, leftCount);
        bvhBuildRecursive(rightIdx, start + leftCount, count - leftCount);
    }

    static void bvhBuild() {
        if (numTriangles == 0) return;

        triIndices = new int[numTriangles];
        for (int i = 0; i < numTriangles; i++)
            triIndices[i] = i;

        numNodes = 0;
        nodeCapacity = 0;
        nodes = null;
        int root = bvhAllocNode();
        bvhBuildRecursive(root, 0, numTriangles);
    }

    // ── BVH Traversal ──────────────────────────────────────────────────

    static HitRecord bvhIntersect(Ray ray) {
        HitRecord best = new HitRecord();
        best.t = ray.tmax;
        best.hit = false;

        // Test spheres
        Vec3[] normalOut = new Vec3[1];
        for (int i = 0; i < numSpheres; i++) {
            wlRaySphereTests++;
            float t = raySphere(ray, spheres[i], normalOut);
            if (t >= 0 && t < best.t) {
                best.t = t;
                best.normal = normalOut[0];
                best.point = vec3_add(ray.origin, vec3_scale(ray.dir, t));
                best.materialId = spheres[i].materialId;
                best.hit = true;
            }
        }

        if (numNodes == 0) return best;

        // Iterative BVH traversal
        int[] stack = new int[64];
        int sp = 0;
        stack[sp++] = 0; // root

        Ray localRay = new Ray(ray.origin, ray.dir, ray.tmin, best.hit ? best.t : ray.tmax);

        float[] uOut = new float[1];
        float[] vOut = new float[1];

        while (sp > 0) {
            int ni = stack[--sp];
            BVHNode node = nodes[ni];
            wlBvhNodesTraversed++;

            if (!rayAABB(localRay, node.bbox))
                continue;

            if (node.triCount > 0) {
                // Leaf node
                for (int i = 0; i < node.triCount; i++) {
                    int ti = triIndices[node.triStart + i];
                    wlRayTriangleTests++;
                    float t = rayTriangle(localRay, triangles[ti], uOut, vOut);
                    if (t >= 0 && t < best.t) {
                        best.t = t;
                        // Interpolate normal
                        Triangle tri = triangles[ti];
                        float w = 1.0f - uOut[0] - vOut[0];
                        best.normal = vec3_normalize(vec3_add(
                            vec3_add(vec3_scale(tri.n0, w), vec3_scale(tri.n1, uOut[0])),
                            vec3_scale(tri.n2, vOut[0])));
                        best.point = vec3_add(ray.origin, vec3_scale(ray.dir, t));
                        best.materialId = triMaterials[ti];
                        best.hit = true;
                        localRay.tmax = t;
                    }
                }
            } else {
                // Internal node
                if (sp + 2 <= 64) {
                    stack[sp++] = node.left;
                    stack[sp++] = node.right;
                }
            }
        }

        return best;
    }

    // ── LCG Random ─────────────────────────────────────────────────────

    static int lcgState; // used as uint32 via int

    static float randf() {
        lcgState = lcgState * 1103515245 + 12345;
        return (float) ((lcgState >>> 16) & 0xFFFF) / 65536.0f;
    }

    // ── Refraction ─────────────────────────────────────────────────────

    // Returns refracted direction, or null for total internal reflection.
    static Vec3 refract(Vec3 incident, Vec3 normal, float iorRatio) {
        float cosI = -vec3_dot(incident, normal);
        float sin2T = iorRatio * iorRatio * (1.0f - cosI * cosI);
        if (sin2T > 1.0f) return null; // Total internal reflection
        float cosT = (float) Math.sqrt(1.0f - sin2T);
        return vec3_add(vec3_scale(incident, iorRatio),
                        vec3_scale(normal, iorRatio * cosI - cosT));
    }

    // ── Fresnel (Schlick) ──────────────────────────────────────────────

    static float fresnelSchlick(float cosI, float ior) {
        float r0 = (1.0f - ior) / (1.0f + ior);
        r0 = r0 * r0;
        float x = 1.0f - Math.abs(cosI);
        return r0 + (1.0f - r0) * x * x * x * x * x;
    }

    // ── Trace Ray ──────────────────────────────────────────────────────

    static Vec3 traceRay(Ray ray, int depth) {
        wlRaysCast++;
        if (depth <= 0)
            return vec3(0, 0, 0);

        HitRecord hit = bvhIntersect(ray);
        if (!hit.hit)
            return vec3(0.05f, 0.05f, 0.08f); // Background

        Material mat = materials[hit.materialId];
        Vec3 color = vec3(0, 0, 0);

        // Ensure normal faces the ray
        Vec3 N = hit.normal;
        boolean inside = false;
        if (vec3_dot(N, ray.dir) > 0) {
            N = vec3_neg(N);
            inside = true;
        }

        Vec3 hitPt = vec3_add(hit.point, vec3_scale(N, 1e-4f)); // Bias

        // ── Direct lighting (area light sampling) ──────────
        if (mat.transparency < 0.5f) {
            lcgState = (int) ((hit.point.x * 12345.6f + hit.point.y * 78901.2f +
                               hit.point.z * 34567.8f + (float) depth) * 1000.0f);

            Vec3 direct = vec3(0, 0, 0);

            for (int s = 0; s < shadowSamples; s++) {
                // Random point on area light
                float lx = lightPos.x + (randf() - 0.5f) * lightSize;
                float lz = lightPos.z + (randf() - 0.5f) * lightSize;
                Vec3 lightPt = vec3(lx, lightPos.y, lz);

                Vec3 toLight = vec3_sub(lightPt, hitPt);
                float dist = vec3_length(toLight);
                Vec3 L = vec3_scale(toLight, 1.0f / dist);

                // Shadow test
                Ray shadowRay = new Ray(hitPt, L, 1e-4f, dist - 1e-4f);
                HitRecord shadowHit = bvhIntersect(shadowRay);

                if (!shadowHit.hit) {
                    float NdotL = Math.max(0.0f, vec3_dot(N, L));
                    float atten = 1.0f / (dist * dist);

                    // Diffuse
                    Vec3 diff = vec3_scale(vec3_mul(mat.diffuse, lightEmission),
                                           NdotL * atten);
                    // Specular (Blinn-Phong)
                    Vec3 H = vec3_normalize(vec3_sub(L, ray.dir));
                    float NdotH = Math.max(0.0f, vec3_dot(N, H));
                    float specVal = (float) Math.pow(NdotH, mat.shininess);
                    Vec3 spec = vec3_scale(vec3_mul(mat.specular, lightEmission),
                                           specVal * atten);

                    direct = vec3_add(direct, vec3_add(diff, spec));
                }
            }
            color = vec3_add(color, vec3_scale(direct, 1.0f / (float) shadowSamples));
        }

        // ── Reflection ─────────────────────────────────────
        if (mat.reflectivity > 0.01f) {
            Vec3 reflDir = vec3_reflect(ray.dir, N);
            Ray reflRay = new Ray(hitPt, reflDir, 1e-4f, 1e6f);
            Vec3 reflColor = traceRay(reflRay, depth - 1);
            color = vec3_add(color, vec3_scale(reflColor, mat.reflectivity));
        }

        // ── Refraction (glass) ─────────────────────────────
        if (mat.transparency > 0.01f) {
            float iorRatio = inside ? mat.ior : (1.0f / mat.ior);
            float cosI = vec3_dot(vec3_neg(ray.dir), N);
            float fr = fresnelSchlick(cosI, mat.ior);

            Vec3 refrDir = refract(ray.dir, N, iorRatio);
            if (refrDir != null) {
                Vec3 refrOrigin = vec3_sub(hit.point, vec3_scale(N, 1e-4f));
                Ray refrRay = new Ray(refrOrigin, refrDir, 1e-4f, 1e6f);
                Vec3 refrColor = traceRay(refrRay, depth - 1);

                // Fresnel blend: reflect + transmit
                Vec3 reflDir = vec3_reflect(ray.dir, N);
                Ray reflRay = new Ray(hitPt, reflDir, 1e-4f, 1e6f);
                Vec3 reflColor = traceRay(reflRay, depth - 1);

                Vec3 glassColor = vec3_add(vec3_scale(reflColor, fr),
                                           vec3_scale(refrColor, (1.0f - fr) * mat.transparency));
                color = vec3_add(color, glassColor);
            } else {
                // Total internal reflection
                Vec3 reflDir = vec3_reflect(ray.dir, N);
                Ray reflRay = new Ray(hitPt, reflDir, 1e-4f, 1e6f);
                Vec3 reflColor = traceRay(reflRay, depth - 1);
                color = vec3_add(color, vec3_scale(reflColor, mat.transparency));
            }
        }

        return color;
    }

    // ── Render ─────────────────────────────────────────────────────────

    static void renderImage(byte[] framebuffer, int width, int height) {
        float invW = 1.0f / (float) width;
        float invH = 1.0f / (float) height;
        float aspect = (float) width / (float) height;
        float fovScale = (float) Math.tan(camFov * 0.5f * 3.14159265f / 180.0f);

        for (int py = 0; py < height; py++) {
            for (int px = 0; px < width; px++) {
                // Pixel center in [-1,1]
                float u = (2.0f * ((float) px + 0.5f) * invW - 1.0f) * aspect * fovScale;
                float v = (1.0f - 2.0f * ((float) py + 0.5f) * invH) * fovScale;

                Vec3 dir = vec3_normalize(vec3_add(
                    vec3_add(vec3_scale(camRight, u), vec3_scale(camUp, v)),
                    camDir));

                Ray ray = new Ray(camPos, dir, 1e-4f, 1e6f);
                Vec3 color = traceRay(ray, maxDepth);
                wlPixelsShaded++;

                // Gamma correction + clamp
                color = vec3_clamp(color, 0.0f, 1.0f);
                int r = (int) (Math.pow(color.x, 1.0f / 2.2f) * 255.0f + 0.5f);
                int g = (int) (Math.pow(color.y, 1.0f / 2.2f) * 255.0f + 0.5f);
                int b = (int) (Math.pow(color.z, 1.0f / 2.2f) * 255.0f + 0.5f);

                int idx = (py * width + px) * 3;
                framebuffer[idx + 0] = (byte) (r > 255 ? 255 : r);
                framebuffer[idx + 1] = (byte) (g > 255 ? 255 : g);
                framebuffer[idx + 2] = (byte) (b > 255 ? 255 : b);
            }
        }
    }

    // ── PPM Writer ─────────────────────────────────────────────────────

    static void writePPM(String path, byte[] fb, int width, int height) throws IOException {
        FileOutputStream fos = new FileOutputStream(path);
        String header = "P6\n" + width + " " + height + "\n255\n";
        fos.write(header.getBytes());
        fos.write(fb, 0, width * height * 3);
        fos.close();
    }

    // ── FNV-1a hash ────────────────────────────────────────────────────

    static int fnv1aHash(byte[] data, int len) {
        int hash = 0x811c9dc5;
        for (int i = 0; i < len; i++) {
            hash ^= (data[i] & 0xFF);
            hash *= 0x01000193;
        }
        return hash;
    }

    // ── Write workload stats JSON ──────────────────────────────────────

    static void writeStats(String path) throws IOException {
        PrintWriter pw = new PrintWriter(new FileWriter(path));
        pw.println("{");
        pw.println("  \"benchmark\": \"sunflow\",");
        pw.println("  \"language\": \"java\",");
        pw.println("  \"counters\": {");
        pw.println("    \"rays_cast\": " + wlRaysCast + ",");
        pw.println("    \"ray_triangle_tests\": " + wlRayTriangleTests + ",");
        pw.println("    \"ray_sphere_tests\": " + wlRaySphereTests + ",");
        pw.println("    \"pixels_shaded\": " + wlPixelsShaded + ",");
        pw.println("    \"bvh_nodes_traversed\": " + wlBvhNodesTraversed);
        pw.println("  },");
        pw.println("  \"allocation\": {");
        pw.println("    \"total_allocs\": " + totalAllocs + ",");
        pw.println("    \"total_bytes\": " + totalBytes);
        pw.println("  }");
        pw.println("}");
        pw.close();
    }

    // ── Main ───────────────────────────────────────────────────────────

    public static void main(String[] args) throws IOException {
        if (args.length < 3) {
            System.err.println("Usage: java JavaSunflow <width> <height> <output.ppm> [stats.json] [shadow_samples] [max_depth]");
            System.exit(1);
        }

        int width = Integer.parseInt(args[0]);
        int height = Integer.parseInt(args[1]);
        String outputPath = args[2];
        String statsPath = args.length > 3 ? args[3] : null;
        shadowSamples = args.length > 4 ? Integer.parseInt(args[4]) : 4;
        maxDepth = args.length > 5 ? Integer.parseInt(args[5]) : 5;

        System.out.println("===== Java sunflow starting =====");
        System.out.println("  Resolution: " + width + "x" + height);
        System.out.println("  Max depth: " + maxDepth + ", Shadow samples: " + shadowSamples);

        // Build scene
        System.out.println("Building scene...");
        sceneCreateCornellBox();
        System.out.println("  " + numTriangles + " triangles, " + numSpheres + " spheres, " + numNodes + " BVH nodes");

        // Camera setup
        camPos = vec3(2.5f, 2.5f, 9.5f);
        Vec3 camTarget = vec3(2.5f, 2.0f, 2.5f);
        camDir = vec3_normalize(vec3_sub(camTarget, camPos));
        Vec3 worldUp = vec3(0, 1, 0);
        camRight = vec3_normalize(vec3_cross(camDir, worldUp));
        camUp = vec3_cross(camRight, camDir);
        camFov = 45.0f;

        // Allocate framebuffer
        int fbSize = width * height * 3;
        byte[] framebuffer = new byte[fbSize];

        // Render
        long startTime = System.nanoTime();
        renderImage(framebuffer, width, height);
        long endTime = System.nanoTime();
        double elapsed = (endTime - startTime) / 1e9;

        int checksum = fnv1aHash(framebuffer, fbSize);
        System.out.printf("Render: %.3fs [checksum: %08x]%n", elapsed, checksum);

        // Write PPM
        writePPM(outputPath, framebuffer, width, height);
        System.out.println("Wrote " + outputPath);

        // Write stats
        if (statsPath != null) {
            writeStats(statsPath);
            System.out.println("Wrote " + statsPath);
        }

        System.out.println("\nSummary:");
        System.out.println("  Rays cast:             " + wlRaysCast);
        System.out.println("  Ray-triangle tests:    " + wlRayTriangleTests);
        System.out.println("  Ray-sphere tests:      " + wlRaySphereTests);
        System.out.println("  Pixels shaded:         " + wlPixelsShaded);
        System.out.println("  BVH nodes traversed:   " + wlBvhNodesTraversed);
        System.out.println("  Total allocations:     " + totalAllocs);
        System.out.println("  Total alloc bytes:     " + totalBytes);
        System.out.printf("  Total time:            %.3f seconds%n", elapsed);

        System.out.printf("===== Java sunflow PASSED in %d msec =====%n", (long)(elapsed * 1000));
    }
}
