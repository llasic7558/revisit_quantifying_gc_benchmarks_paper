# cpp-sunflow — Faithful Port of the Sunflow Library as Used by DaCapo

**Date:** 2026-04-23
**Status:** Design approved, pending phased implementation plans
**Scope:** Per-benchmark design brief for cpp-sunflow. Amends the umbrella `2026-04-22-cpp-faithful-ports-design.md` §7.1, which had approximated the class graph from memory.

## 1. Relationship to existing C port and Java references

The existing `c-sunflow/` is **not** a port of the DaCapo sunflow benchmark. It is a bespoke Whitted ray tracer built for the C replication study, validated against a hand-written `c-sunflow/JavaSunflow.java` reference. Its scene (Cornell box + teapots) and algorithms (Whitted, simple BVH) are distinct from DaCapo's sunflow.

DaCapo's sunflow benchmark runs the **actual Sunflow 0.07.2 library** (bundled at `dacapo-23.11-MR2-chopin/jar/sunflow/sunflow-0.07.2.jar`), entry `org.sunflow.Benchmark.main()`, which:

- Constructs a hard-coded scene via `SunflowAPI` builder calls in `kernelBegin()`.
- Renders it at a resolution set by constructor parameters (small=20, default=400, large=1000).
- Validates the rendered framebuffer against a bundled reference image (`resources/golden_0020.png`, `golden_0400.png`, `golden_1000.png`) pixel-by-pixel with an error threshold.

`cpp-sunflow` is a faithful C++/`shared_ptr` port of Sunflow 0.07.2, restricted to the class graph reachable from `Benchmark.kernelMain()`. The C port's algorithms are **not** reused (different tracer; different scene). cpp-sunflow bodies come from the **upstream Sunflow Java source**, transliterated into C++ with the cpp-common rules.

## 2. Goal

Add a third row — C++ + `shared_ptr` faithful Sunflow port — to the DaCapo sunflow comparison table alongside Java (DaCapo jar) and C (`c-sunflow/`, the bespoke Whitted tracer).

| Row | Representation |
|---|---|
| Java + stock GC | `dacapo-23.11-MR2-chopin.jar` sunflow |
| C + malloc/free | existing `c-sunflow/` (bespoke Whitted tracer) |
| **C++ + shared_ptr, Java-shaped** | **new `cpp-sunflow/` — this design** |

**Important methodological note in the paper's methods section:**
> The C baseline for sunflow is a bespoke Whitted ray tracer; the C++ baseline is a faithful port of the Sunflow 0.07.2 library as used by DaCapo. The three rows therefore do not share algorithms, only the Cornell-style radiosity workload class. Wall-clock comparisons remain valid for memory-management overhead because each row is measured against DaCapo's sunflow workload as defined by the harness.

This must be disclosed. We trade "algorithms held constant" for "structural faithfulness to Java" on this benchmark only.

## 3. Scope — what's in, what's out

### In scope: the Benchmark-reachable class graph

The Sunflow 0.07.2 jar contains 255 `.class` files (170 top-level). Not all are reachable from `Benchmark.kernelMain()`. The port is restricted to classes actually instantiated or virtually dispatched through during a single run of `Benchmark.main(new String[]{"-small"})` at each of the three resolutions.

Determined empirically in Phase 0 via JFR class-load profiling on a real DaCapo sunflow run. Expected reachable surface (from manual inspection of `Benchmark.class`):

**Math / image primitives** (~15 classes):
`Point3`, `Vector3`, `Color`, `Matrix4`, `Point2`, `BoundingBox`, `Ray`, `OrthoNormalBasis`.

**Scene / API layer** (~15 classes):
`SunflowAPI`, `Scene`, `RenderObject`, `RenderObjectMap`, `ParameterList`, `Options`, `Instance`, `InstanceList`, `Geometry`, `IntersectionState`, `ShadingState`.

**Primitives** (`PrimitiveList` abstract + concretions used by the Benchmark scene):
Likely `Sphere`, `TriangleMesh`, plus possibly `BanchoffSurface`, `CornellBox`, `Plane`, `QuadMesh` — the exact set depends on what `kernelBegin()` builds.

**Shaders** (`Shader` abstract + concretions):
Based on the Benchmark scene. Candidates from `org/sunflow/core/shader/*`: `DiffuseShader`, `PhongShader`, `GlassShader`, `MirrorShader`, `TexturedPhongShader`, `ConstantShader`, `AmbientOcclusionShader`. Reachable set determined in Phase 0.

**Lights** (`LightSource` abstract + concretions):
Candidates: `PointLight`, `DirectionalSpotlight`, `SphereLight`, `TriangleMeshLight`, `SunSkyLight`.

**Acceleration structure** (`AccelerationStructure` abstract):
Options are `KDTree`, `BoundingIntervalHierarchy`, `UniformGrid`, `NullAccelerator` + `AccelerationStructureFactory`. Benchmark scene likely uses `KDTree`; confirm in Phase 0.

**Camera + lens** (`Camera`, `CameraLens` abstract):
`Camera` + `PinholeLens` (very likely), possibly `ThinLens`.

**Filter** (`Filter` abstract + factory):
Box/Triangle/Gaussian etc. Benchmark picks one — Phase 0 confirms.

**BucketOrder** (abstract + concretions):
Typically `HilbertBucketOrder` or `SpiralBucketOrder`. Phase 0 confirms.

**ImageSampler** + **GIEngine** (both abstract):
`BucketRenderer` (the standard sampler) + some `GIEngine` for global illumination — Benchmark-dependent.

**LightServer, PhotonStore, RenderObject support** — utility classes.

Expected total: **~80–120 classes**, roughly 8–12× the cpp-biojava/a3 surface. Confirmed precisely in Phase 0.

### Out of scope (excluded from reachable graph)

- `SunflowGUI.*` — Swing GUI; not used by `Benchmark`.
- `RealtimeBenchmark` — separate entry, not DaCapo's.
- Unused `CameraLens` / `ImageSampler` / `Filter` / `BucketOrder` / `Shader` / `Light` / `GIEngine` / `AccelerationStructure` subclasses — only port the one the benchmark selects.
- `SceneParser` hierarchy — Benchmark builds its scene programmatically, no parser needed.
- `Display` implementations other than what `Benchmark` uses itself (it implements `Display` directly).
- `OpenExrDisplay`, `FrameDisplay`, `ImgPipeDisplay`, `FastDisplay` — not used.

### Out of scope (deferred)

- Photon mapping (`CausticPhotonMap`, `GlobalPhotonMap`, `InstantGI`, `IrradianceCacheGIEngine`) — only port the GIEngine the Benchmark selects; the others are deferred.
- Texture loading (`Texture`, `TextureCache`, bitmap readers) — only if Benchmark uses textures; confirm in Phase 0.

## 4. Correctness gate

Validate cpp-sunflow output against the **reference image bundled inside the Sunflow jar** (`resources/golden_NNNN.png`). `Benchmark` itself does this: renders → compares pixel-by-pixel against the appropriate `golden_*.png` → reports pass/fail based on an internal `errorThreshold`.

cpp-sunflow reuses the same golden images (extract from the jar or access via filesystem) and the same threshold. The equivalence test:
1. Run `cpp-sunflow -s small` → produces 20×20 framebuffer.
2. Load `golden_0020.png` from the jar.
3. Compute `Benchmark.validate(framebuffer, golden)` equivalent: pixel-diff within threshold.
4. Pass = zero pixels exceed threshold. Fail = any pixel does.

Same for `default` (400×400 vs `golden_0400.png`) and `large` (1000×1000 vs `golden_1000.png`).

If byte-identical PNG is achievable, aim for that — but the original Java benchmark tolerates a small error threshold, so matching that tolerance is sufficient.

## 5. Fidelity rules (inherited from cpp-biojava/a3 + cpp-common)

Same rules as the umbrella spec §6, reiterated for clarity:

1. **Every heap-allocated Java object → `std::shared_ptr<T>`.** Includes value-like objects that Sunflow heap-allocates (e.g. `Point3`, `Vector3`, `Color`). No `std::unique_ptr`, no raw owning pointers.
2. **No `final`. No devirtualization.** Virtuals stay virtual; `-fno-devirtualize` sanity build must show vtable calls on the hot path (ray intersection).
3. **Algorithm bodies reuse upstream Sunflow Java source**, transliterated. The C port's algorithms are **not** reused (different tracer).
4. **Image-output validation gate blocks all measurement** — threshold matches `Benchmark`'s `errorThreshold`.
5. **Singletons are Meyer's statics** where Java uses a singleton pattern.

## 6. Repository layout

```
benchmarks/
├── c-sunflow/                 # existing — untouched
├── cpp-sunflow/               # NEW
│   ├── CMakeLists.txt
│   ├── upstream/              # vendored Sunflow 0.07.2 Java source (reference only)
│   │   └── README.md          # provenance + license
│   ├── include/
│   │   └── sunflow/           # mirrors org/sunflow/ package layout
│   │       ├── image/         # Color, etc.
│   │       ├── math/          # Point3, Vector3, Matrix4, etc.
│   │       ├── core/          # Ray, Scene, SunflowAPI, Shader, Light, etc.
│   │       │   ├── accel/
│   │       │   ├── bucket/
│   │       │   ├── camera/
│   │       │   ├── gi/
│   │       │   ├── light/
│   │       │   ├── primitive/
│   │       │   └── shader/
│   │       └── system/
│   ├── src/                   # .cpp files mirroring include/ layout
│   ├── Benchmark.{hpp,cpp}    # port of org.sunflow.Benchmark
│   ├── main.cpp               # bench::parse_args entry point
│   ├── test_*_main.cpp        # unit tests per subsystem
│   ├── test_sunflow_equivalence.py  # PNG-validation gate
│   └── scratch/
└── cpp-common/                # unchanged
```

The `upstream/` directory holds the Apache-2-licensed Sunflow Java source as a reference — not compiled, not built. Used by implementers to cross-reference algorithm bodies. LICENSE tracked in `upstream/LICENSE`. Source pulled from https://sourceforge.net/projects/sunflow/ or a verified mirror; SHA-256 of the archive pinned in `upstream/README.md` for reproducibility.

## 7. Phased decomposition

15+ sessions total — too large for a single implementation plan. Each phase below becomes its own `writing-plans` invocation. Every phase has a correctness gate (its own unit tests) before the next phase begins.

| Phase | Work | Est. sessions |
|---:|---|---:|
| **0** | Research & scaffold: extract Sunflow source, run DaCapo sunflow with class-load profiling to enumerate reachable classes, set up cpp-sunflow/ skeleton, CMakeLists.txt, register with top-level + benchmarks.yaml, extract `golden_NNNN.png` images, stub `test_sunflow_equivalence.py`. No Sunflow code ported yet. | 2 |
| **1** | Math + image primitives: `Point3`, `Vector3`, `Color`, `Matrix4`, `Point2`, `OrthoNormalBasis`, `Ray`, `BoundingBox`. All as `shared_ptr`-held classes (even though they're value-like in spirit). Unit tests per primitive with byte-equal results vs Java reference tests. | 2 |
| **2** | Scene graph foundation: `RenderObject`, `RenderObjectMap`, `ParameterList`, `Options`, `Instance`, `InstanceList`, `Geometry`, `IntersectionState`, `ShadingState`, skeleton `Scene`, skeleton `SunflowAPI`. | 2 |
| **3** | Primitives: `PrimitiveList` abstract + the concretions actually used by the Benchmark scene (likely `Sphere`, `TriangleMesh`, possibly others). Ray-primitive intersection tests. | 2 |
| **4** | Shaders: `Shader` abstract + Benchmark-used concretions. | 1–2 |
| **5** | Lights: `LightSource` abstract + Benchmark-used concretions. `LightServer` + `LightSample`. | 1 |
| **6** | Acceleration: `AccelerationStructure` abstract + the one `Benchmark` selects (likely `KDTree` or `BIH`) + `AccelerationStructureFactory`. | 2 |
| **7** | Camera + lens + filter + bucket order: concretions used by Benchmark. | 1 |
| **8** | Image sampling + GI: `ImageSampler` (abstract) → `BucketRenderer`. `GIEngine` (abstract) → whichever concrete engine Benchmark uses. | 2 |
| **9** | Integration: port `org.sunflow.Benchmark` itself, main.cpp with `bench::parse_args`, wire alloc tracking, run full render, validate against `golden_NNNN.png` at small/default/large. | 1–2 |
| | **Total** | **~16–18 sessions** |

Each phase's implementation plan is written only after the preceding phase lands green. Phase 0's plan comes first; subsequent phases are refined based on what Phase 0 reveals about the reachable class set.

## 8. Build + harness integration

Same pattern as cpp-biojava: `CMakeLists.txt` with allocator variants via `cmake/AllocatorVariants.cmake`, linking `cpp_common_alloc_track` + `cpp_common_mallinfo_check`. `bench_driver.hpp` for argv parsing.

`benchmarks.yaml` entry:

```yaml
- name: sunflow-cpp
  tags: [core, cpp-port]
  description: "Sunflow ray tracer — C++ shared_ptr mirror of DaCapo Sunflow library"
  c:
    cwd: cpp-sunflow
    binary: ./sunflow
    args: ["-s", "{size}", "--output", "scratch/out.png"]
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds: {small: 1, default: 90, large: 600}
  java:
    dacapo_name: sunflow
    dacapo_args: ["-t", "1"]
    warmup_iterations: {small: 1, default: 3, large: 2}
    oracle_csv: "../oracles/sunflow_{size}_liveness.csv"
    heap_sweep: ["16m", "32m", "64m", "128m", "256m", "512m"]
    heap_sweep_multipliers: [1.0, 1.25, 1.5, 2.0, 3.0, 4.0, 6.0]
    expected_seconds: {small: 10, default: 300, large: 900}
```

## 9. Out of scope for this design

- **Bespoke "simplified" cpp-sunflow** based on JavaSunflow.java — rejected (path A from the brainstorming).
- **Refactoring c-sunflow** — stays untouched.
- **Texture loading** beyond what the Benchmark scene requires — deferred.
- **Multi-GIEngine support** — only the one Benchmark uses.
- **Photon mapping concretions Benchmark doesn't select** — deferred.

## 10. Open questions for Phase 0

1. What exact concrete classes does `Benchmark.kernelBegin()` construct? (Empirical answer via class-load profiling.)
2. What acceleration structure does it select? KDTree / BIH / UniformGrid?
3. What GIEngine? Path-tracing, irradiance cache, ambient occlusion, fake?
4. What lighting? Is it a single light source or multiple?
5. What shader set? Specifically which materials?
6. Are there any texture files bundled in the jar or scene?
7. The `errorThreshold` in `Benchmark` — what is it, and do we match it byte-for-byte or allow its tolerance?
8. Does the Benchmark scene use `TriangleMesh` loaded from a file, or programmatically constructed?

Phase 0's plan resolves these by running DaCapo sunflow with `-Xlog:class+load=info` or a custom classloader tap + by decompiling `Benchmark.class` to read its `kernelBegin()` body.

## 11. License + attribution

Sunflow 0.07.2 is MIT-licensed (per the upstream sourceforge project). The vendored `upstream/` directory must include `upstream/LICENSE` with the original MIT license text. C++ ported files carry a header comment attributing the algorithm source, e.g.:

```cpp
// Algorithm transliterated from Sunflow 0.07.2, <upstream path>.
// Original copyright: (c) Christopher Kulla.
// Upstream license: MIT.
```

cpp-sunflow as a whole is part of this research study and inherits whatever license the benchmarks tree uses.
