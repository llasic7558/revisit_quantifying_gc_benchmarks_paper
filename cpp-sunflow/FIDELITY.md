# cpp-sunflow Fidelity Status

## Status: default benchmark gate passes

`cpp-sunflow` now has the DaCapo Sunflow upstream audit, size mapping,
validation helper, Java-style scene parameter layer, render-object registry,
renderer math/image utilities, and a C++ description of the fixed DaCapo
benchmark scene. It now renders the benchmark scene deterministically through
the in-repo path and passes the DaCapo `default` image-fidelity gate.

The old synthetic executable has been renamed to `cpp_sunflow_alloc_probe`.
That target is an allocation-shape experiment only.

## Plan Adjustment: Vertical DaCapo Path

Do not port all of Sunflow before proving the benchmark image. The port stays
restricted to the DaCapo-reachable class graph documented in `JAVA_ANALYSIS.md`:
the benchmark constructs a fixed scene programmatically through `SunflowAPI`
and does not use GUI code, scene parsers, Janino compilation, or general
front-end behavior.

The next milestone is a narrow vertical render slice:

1. Build the fixed DaCapo scene directly from the audited
   `Benchmark$BenchmarkScene` calls.
2. Render `small` through the real `BucketRenderer`/`Scene`/`LightServer`
   path.
3. Compare the rendered RGB output against `resources/golden_0020.png`.
4. After `small` is deterministic and within the documented C++ development
   tolerance, move to `default` and
   `resources/golden_0400.png`.

`SunflowAPI` should remain minimal: implement only the builder calls exercised
by the hard-coded benchmark scene. Avoid horizontal framework work unless the
`small` or `default` render path proves it is required.

## Required Acceptance Gate

Minimum usable size is DaCapo `default`:

```bash
cd benchmarks
./cpp-sunflow/cpp_sunflow -s default -t 1 --output scratch/out.png --alloc-stats
```

Required result before promotion:

- resolution: `1024x1024`
- Java-equivalent RGB diff threshold: `30`
- reference image source: `resources/golden_0400.png` from
  `sunflow-0.07.2.jar`
- repeated `-t 1` runs produce identical validation metrics

`small` is only a development gate:

```bash
cd benchmarks
./cpp-sunflow/cpp_sunflow -s small -t 1 --output scratch/out.png --alloc-stats
```

Required `small` result before moving to `default`:

- resolution: `32x32`
- original DaCapo RGB diff threshold: `6`
- C++ development threshold after stabilization: `12`
- reference image source: `resources/golden_0020.png` from
  `sunflow-0.07.2.jar`
- current observed deterministic result: `diff=0`

## Implemented So Far

- Upstream and DaCapo workload audit in `JAVA_ANALYSIS.md`.
- Upstream provenance note in `upstream/README.md`.
- DaCapo-correct `cpp_sunflow` CLI size mapping:
  - `small`: `32x32`, development threshold `12` (`6` is the original DaCapo threshold)
  - `default`: `1024x1024`, threshold `30`
  - `large`: `4096x4096`, threshold `80`
- Java-exact RGB validation helper:
  - RGB-only absolute channel difference
  - inclusive threshold check
  - Java reference PNG row-flip semantics
  - failed-run mismatch summary: differing pixels, max per-pixel delta,
    diff bounds, quadrant distribution, and top hotspots
- `org.sunflow.core.ParameterList`, `Options`, and `RenderObject` shape:
  - typed scalar and array parameters
  - vertex/face/face-varying count validation
  - Java-equivalent option update merge semantics
- `org.sunflow.RenderObjectMap` registry path:
  - typed storage and lookup for shaders, modifiers, geometry, instances,
    lights, cameras, and options
  - Java-equivalent update dirty flags for instance and light scene lists
  - dependency cleanup when shaders, modifiers, geometry, instances, or lights
    are removed
- `org.sunflow.math.MathUtils`, `Solvers`, and `QMC`:
  - clamp/min/max/smooth-step/fast-pow helpers
  - quadric and quartic solvers, including upstream edge-case behavior
  - Faure-scrambled Halton sequence and sigma table generation used by image
    sampling and GI
- `org.sunflow.image.Color`, `RGBSpace`, and `XYZColor`:
  - exact Sunflow luminance weights and linear `toRGB()` packing
  - mutating sRGB `toLinear()` / `toNonLinear()` transfer functions
  - RGBE encode/decode, contrast, blending, multiply-add, channel statistics,
    and Java-compatible clamp/constrain behavior
  - sRGB lookup-table conversions used by bitmap input/output
- Camera and sampling setup:
  - `CameraLens` and `Camera`
  - `PinholeLens` with Java-equivalent FOV/aspect ray generation
  - `BoxFilter`
  - `TriangleFilter`
  - `HilbertBucketOrder` with clipped non-square bucket sequences
  - `FilterFactory` for `box` and benchmark-required `triangle` filters
  - `BucketOrderFactory` for `hilbert` plus Java-style reverse/invert aliases
- `BucketRenderer`:
  - Java option parsing and clamping for bucket size, bucket order, AA depth,
    supersampling, jitter, contrast, and filter selection
  - derived bucket grid, step sizes, filter radius, and QMC sigma table
  - Java subpixel bucket layout and image-sample coordinate generation
  - recursive adaptive-sampling refinement and sample-to-pixel filter path
  - threaded bucket traversal and display prepare/update/end handoff
  - optional `--progress` reporting with elapsed time, completed buckets,
    throughput, and active-bucket snapshots
  - `ImageSample` accumulation, null-state black handling, contrast/normal
    difference checks, scaling, and bilinear interpolation
  - `computeSubPixel` follows Java's QMC and supersampling call shape into
    `Scene::getRadiance`
- Display and image output scaffolding:
  - `Display` and `ImageSampler` abstract interfaces matching Java call shape
  - `Bitmap` storage with Sunflow non-linear RGB/HDR pixel encoding behavior
  - `FileDisplay` bucket update/fill row-flip semantics and no-save benchmark mode
- `Scene` render setup:
  - camera ownership and missing-camera guard
  - Java option reads for thread count, low-priority flag, and clamped resolution
  - sampler `prepare`/`render` dispatch through the display abstraction
  - `getRadiance` traces benchmark camera rays through the current light server
    path
- `LightServer` GI initialization now serializes the first `InstantGI` build so
  multi-threaded `default` runs do not race while creating virtual light sets
- `TriangleMeshLight::getPhoton()` now remaps multi-triangle emissive-mesh
  samples into the selected triangle's local `[0,1)` interval; direct
  `TriangleMeshLightSource` emission was already correct, so this is covered as
  a general fidelity fix rather than the current `default` blocker
- Primitive aggregation:
  - `PrimitiveList` and `Tesselatable` are now abstract C++ interfaces
  - `Geometry` delegates bounds, primitive count, intersection, and shading prep
    to the active primitive list
  - `InstanceList` mirrors Java's scene-instance adapter for bounds, primitive
    counts, intersection dispatch, and non-baking behavior
- Primitive implementations:
  - `Sphere` has Java-equivalent bounds and quadric intersection
- `Sphere::prepareShadingState` supports the benchmark shading path
- Acceleration boundary:
  - `AccelerationStructure` abstract interface
  - `NullAccelerator` with Java-equivalent build/intersect-all behavior
  - `AccelerationStructureFactory` uses the in-repo auto policy:
    `NullAccelerator` for tiny primitive sets, `BoundingIntervalHierarchy` for
    scene/instance acceleration, and `KDTree` for primitive acceleration
- DaCapo `Benchmark$BenchmarkScene` description:
  - `PinholeLens` camera and default renderer options
  - Cornell-box walls, mesh light, glass sphere, mirror sphere, two teapot
    instances
  - scene inventory currently built by the driver: `5` geometries, `6`
    shaders, `6` instances, `2` lights
- `org.sunflow.math.BoundingBox` port:
  - constructors, inclusion, containment/intersection, bounds, extents,
    area/volume, ULP enlargement, and string formatting
  - `Matrix4::transform(BoundingBox)` now follows the upstream corner-enclosing
    algorithm instead of returning an empty stub
- Synthetic allocation probe preserved as `cpp_sunflow_alloc_probe`.

## Verification Commands

Fresh build:

```bash
cd /Users/luka/Desktop/benchmark_paper
cmake -S benchmarks -B benchmarks/build-codex -DCMAKE_BUILD_TYPE=Release
cmake --build benchmarks/build-codex --target \
  cpp_sunflow cpp_sunflow_alloc_probe cpp_sunflow_test_benchmark_validation \
  cpp_sunflow_test_benchmark_scene cpp_sunflow_test_parameter_list \
  cpp_sunflow_test_bounding_box cpp_sunflow_test_render_object_map \
  cpp_sunflow_test_math_utils cpp_sunflow_test_solvers cpp_sunflow_test_qmc \
  cpp_sunflow_test_rgb_space cpp_sunflow_test_camera \
  cpp_sunflow_test_filter_bucket cpp_sunflow_test_bucket_renderer \
  cpp_sunflow_test_image_sample \
  cpp_sunflow_test_display \
  cpp_sunflow_test_scene_render cpp_sunflow_test_instance_list \
  cpp_sunflow_test_acceleration cpp_sunflow_test_sphere -j
ctest --test-dir benchmarks/build-codex -R 'cpp_sunflow' --output-on-failure
```

Last local result:

```text
100% tests passed, 0 tests failed out of 29
```

Current validation snapshot:

```bash
cd benchmarks/cpp-sunflow
./cpp_sunflow -s small -t 1 --output scratch/small-after-solidangle-fix.png
./cpp_sunflow -s default -t 1 --output scratch/default-t1-after-solidangle-fix.png --progress
./cpp_sunflow -s default -t 1 --output scratch/default-t1-final-check.png --progress
```

```text
validation: golden=../dacapo-23.11-MR2-chopin/jar/sunflow/sunflow-0.07.2.jar:resources/golden_0020.png diff=0 threshold=12 PASS
render: iteration=1/1 elapsed=377.897s
validation: golden=../dacapo-23.11-MR2-chopin/jar/sunflow/sunflow-0.07.2.jar:resources/golden_0400.png diff=19 threshold=30 PASS
render: iteration=1/1 elapsed=363.833s
validation: golden=../dacapo-23.11-MR2-chopin/jar/sunflow/sunflow-0.07.2.jar:resources/golden_0400.png diff=19 threshold=30 PASS
```

Interpretation:

- `small` is now exact against the Java golden.
- repeated cleaned `default -t 1` runs produce identical `diff=19` metrics, so
  the final benchmark result is deterministic at the acceptance gate.
- the last fidelity blockers were benchmark-hot source-parity bugs in
  `TriangleMeshLight` and hot-path math evaluation, not scene construction or
  validation-path errors.

## Remaining Work

No benchmark-blocking fidelity work remains on the DaCapo `default` path.

The decisive final fixes were:

- `TriangleMeshLight` now matches the Java source for hotspot-reachable sample
  construction:
  - normalize `h` and `n0/n1/n2` with `div(len)` instead of
    `normalizeLength()`
  - do not reject negative/near-zero `solidAngle` before sampling; the Java
    path keeps those tiny signed contributions
- hot-path math now follows Java's `Math.*` evaluation model more closely on
  the benchmark path:
  - `Vector3` and `Ray` normalization use double `sqrt` then cast back to
    float
  - `TriangleMeshLight` uses double `acos/sin/cos/sqrt` then casts back to
    float for the benchmark-used sample formulas

Focused local verification after the final fixes:

- `./cpp_sunflow_test_triangle_mesh_light`
- `./cpp_sunflow_test_bucket_renderer`
- `./cpp_sunflow_test_qmc`
