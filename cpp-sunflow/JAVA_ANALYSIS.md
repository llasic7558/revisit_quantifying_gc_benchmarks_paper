# cpp-sunflow Java Workload Analysis

## DaCapo And Upstream Inputs

- DaCapo benchmark: `sunflow`
- DaCapo version: `23.11-MR2-chopin`
- DaCapo harness class: `org.dacapo.harness.Sunflow`
- Java benchmark class: `org.sunflow.Benchmark`
- Primary upstream library: `jar/sunflow/sunflow-0.07.2.jar`
- Secondary upstream jar listed by DaCapo: `jar/lib/janino/janino-2.5.15.jar`
- DaCapo jar checksums from `META-INF/md5/sunflow.MD5`:
  - `sunflow-0.07.2.jar`: `cdc06bc353e02abf4ad175028f77788d`
  - `janino-2.5.15.jar`: `c4294ac4e3f0da028271f7b893333800`
- Official source archive used for audit: `sunflow-src-v0.07.2.zip`
  - URL: `https://downloads.sourceforge.net/project/sunflow/sunflow-src/v0.07.2/sunflow-src-v0.07.2.zip`
  - SHA-256 captured locally: `66f260c40004eddf74d999e63329f36f9497116b2c8957c6600adb7fc6f96467`
- Source license: MIT, copyright 2003-2007 Christopher Kulla.
- Sunflow README notes Janino as the only third-party library.

## Size Mapping

DaCapo does not call `Benchmark.main("-bench", ...)` directly. The harness
reflects the six-argument constructor:

```text
Benchmark(int resolution,
          boolean showOutput,
          boolean showBenchmarkOutput,
          boolean saveOutput,
          int threads,
          int errorThreshold)
```

Size presets from `META-INF/cnf/sunflow.cnf`:

| Size | Constructor resolution | Error threshold | Thread limit |
| --- | ---: | ---: | ---: |
| `small` | 32 | 6 | 32 |
| `default` | 1024 | 30 | 1024 |
| `large` | 4096 | 80 | 4096 |

The C++ port uses `small` only as a development gate. The minimum usable
benchmark target is `default` at `1024x1024`.

## Reference Commands

From `benchmarks/`:

```bash
java -jar dacapo-23.11-MR2-chopin.jar sunflow -s small -n 1 -t 1
java -jar dacapo-23.11-MR2-chopin.jar sunflow -s default -n 1 -t 1
```

Class-load audit command:

```bash
java -Xlog:class+load=info -jar dacapo-23.11-MR2-chopin.jar \
  sunflow -s default -n 1 -t 1 2>&1 |
  rg 'org\.sunflow|org\.codehaus\.janino'
```

## Reachable Class Set

The default-size class-load audit loaded these benchmark-relevant classes:

```text
org.sunflow.Benchmark
org.sunflow.Benchmark$BenchmarkScene
org.sunflow.RenderObjectMap
org.sunflow.RenderObjectMap$1
org.sunflow.RenderObjectMap$RenderObjectHandle
org.sunflow.RenderObjectMap$RenderObjectType
org.sunflow.SunflowAPI
org.sunflow.core.AccelerationStructure
org.sunflow.core.AccelerationStructureFactory
org.sunflow.core.BucketOrder
org.sunflow.core.Camera
org.sunflow.core.CameraLens
org.sunflow.core.CausticPhotonMapInterface
org.sunflow.core.Display
org.sunflow.core.Filter
org.sunflow.core.GIEngine
org.sunflow.core.Geometry
org.sunflow.core.ImageSampler
org.sunflow.core.Instance
org.sunflow.core.InstanceList
org.sunflow.core.IntersectionState
org.sunflow.core.IntersectionState$StackNode
org.sunflow.core.LightSample
org.sunflow.core.LightServer
org.sunflow.core.LightServer$1
org.sunflow.core.LightSource
org.sunflow.core.Modifier
org.sunflow.core.Options
org.sunflow.core.ParameterList
org.sunflow.core.ParameterList$1
org.sunflow.core.ParameterList$FloatParameter
org.sunflow.core.ParameterList$InterpolationType
org.sunflow.core.ParameterList$Parameter
org.sunflow.core.ParameterList$ParameterType
org.sunflow.core.PhotonStore
org.sunflow.core.PrimitiveList
org.sunflow.core.Ray
org.sunflow.core.RenderObject
org.sunflow.core.Scene
org.sunflow.core.SceneParser
org.sunflow.core.Shader
org.sunflow.core.ShadingState
org.sunflow.core.ShadingState$LightSampleIterator
org.sunflow.core.Tesselatable
org.sunflow.core.accel.BoundingIntervalHierarchy
org.sunflow.core.accel.BoundingIntervalHierarchy$BuildStats
org.sunflow.core.accel.KDTree
org.sunflow.core.accel.KDTree$BuildStats
org.sunflow.core.accel.KDTree$BuildTask
org.sunflow.core.accel.NullAccelerator
org.sunflow.core.bucket.BucketOrderFactory
org.sunflow.core.bucket.HilbertBucketOrder
org.sunflow.core.camera.PinholeLens
org.sunflow.core.filter.FilterFactory
org.sunflow.core.filter.TriangleFilter
org.sunflow.core.gi.GIEngineFactory
org.sunflow.core.gi.InstantGI
org.sunflow.core.gi.InstantGI$PointLight
org.sunflow.core.gi.InstantGI$PointLightStore
org.sunflow.core.light.TriangleMeshLight
org.sunflow.core.light.TriangleMeshLight$TriangleLight
org.sunflow.core.primitive.Sphere
org.sunflow.core.primitive.TriangleMesh
org.sunflow.core.primitive.TriangleMesh$1
org.sunflow.core.primitive.TriangleMesh$WaldTriangle
org.sunflow.core.renderer.BucketRenderer
org.sunflow.core.renderer.BucketRenderer$BucketThread
org.sunflow.core.renderer.BucketRenderer$ImageSample
org.sunflow.core.renderer.ProgressiveRenderer
org.sunflow.core.shader.DiffuseShader
org.sunflow.core.shader.GlassShader
org.sunflow.core.shader.MirrorShader
org.sunflow.core.tesselatable.BezierMesh
org.sunflow.core.tesselatable.Teapot
org.sunflow.image.Color
org.sunflow.image.RGBSpace
org.sunflow.math.BoundingBox
org.sunflow.math.MathUtils
org.sunflow.math.Matrix4
org.sunflow.math.OrthoNormalBasis
org.sunflow.math.Point2
org.sunflow.math.Point3
org.sunflow.math.QMC
org.sunflow.math.Solvers
org.sunflow.math.Vector3
org.sunflow.system.BenchmarkTest
org.sunflow.system.Memory
org.sunflow.system.SearchPath
org.sunflow.system.Timer
org.sunflow.system.UI
org.sunflow.system.UI$Module
org.sunflow.system.UI$PrintLevel
org.sunflow.system.UserInterface
org.sunflow.system.ui.ConsoleInterface
org.sunflow.util.FastHashMap
org.sunflow.util.FastHashMap$Entry
org.sunflow.util.FastHashMap$EntryIterator
org.sunflow.util.IntArray
```

Janino classes loaded during the default audit:

```text
org.codehaus.janino.CompileException
org.codehaus.janino.Parser$ParseException
org.codehaus.janino.Scanner$ScanException
org.codehaus.janino.util.CausedException
org.codehaus.janino.util.LocatedException
```

These Janino classes are exception/support classes; no benchmark scene path
uses Janino to compile code. The C++ port records Janino as an upstream
dependency but does not need an embedded compiler.

## Workload Shape

`Benchmark$BenchmarkScene` builds a fixed Cornell-box-style scene
programmatically through `SunflowAPI`, then renders it through the configured
image sampler. There is no external scene parser or input file for the DaCapo
workload.

Scene components:

- camera: `PinholeLens`
- object inventory from `Benchmark$BenchmarkScene`: `5` geometries, `6`
  shaders, `6` instances, `2` triangle-light sources
- resolution: DaCapo preset
- anti-aliasing: `aa.min = -1`, `aa.max = 1`
- filter: `triangle`
- bucket order: `hilbert`
- bucket size: `32`
- global illumination: `igi`, `gi.igi.samples = 90`, `gi.igi.c = 0.000008`
- walls: `TriangleMesh` with gray/red/blue diffuse shaders
- area light: `TriangleMeshLight`
- objects: one glass sphere, one mirror sphere, two teapot instances
- acceleration: BIH and KD-tree classes are both loaded; port both reachable
  paths before claiming default equivalence.

This benchmark tests object-heavy global illumination ray tracing: scene
construction, acceleration structure build/traversal, bucket scheduling,
anti-aliased image sampling, shader dispatch, reflection/refraction recursion,
and global illumination sampling.

## Validation Rules

`Benchmark.kernelEnd()` compares rendered RGB pixels to the bundled reference
image and sums absolute channel differences. The run passes if total
difference is less than or equal to the constructor threshold.

The C++ validation must match this rule:

- flip PNG rows exactly as Java does when loading reference images
- compare only RGB channels
- sum `abs(native - reference)` over R, G, and B
- pass if `diff <= threshold`

DaCapo's jar contains:

```text
resources/golden_0020.png
resources/golden_0400.png
resources/golden_1000.png
```

The official source archive contains additional development goldens but not
DaCapo's default `1024x1024` golden. For DaCapo-sized validation, use the
goldens from `sunflow-0.07.2.jar` and the thresholds passed by DaCapo.

## C++ Porting Policy

This port should use C++ features that preserve Java's architecture:

- namespace layout mirrors Java packages
- Java interfaces become abstract base classes with virtual methods
- heap-owned Java objects become `std::shared_ptr<T>` unless a primitive array
  or thread-local lifetime is explicit
- Java collections map to STL containers or small compatibility wrappers with
  matching iteration and lookup behavior
- RAII owns files, decoded images, buffers, and temporary work queues
- the existing C Sunflow port is not an algorithm source

The current `cpp_sunflow_alloc_probe` is an allocation-shape experiment only.
It must not be used as the `sunflow-cpp` benchmark row.
