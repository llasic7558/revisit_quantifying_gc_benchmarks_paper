#ifndef CPP_SUNFLOW_CORE_FORWARD_HPP
#define CPP_SUNFLOW_CORE_FORWARD_HPP

// Opaque forward declarations for core types referenced by IntersectionState
// and ShadingState but not yet ported. Callers may only handle these by
// pointer/reference until the type is fully defined in a later phase.

namespace org { namespace sunflow { namespace core {

// org.sunflow.core.Instance — geometry instance in the scene. IntersectionState
// holds non-owning Instance* pointers (Java's `current` and `instance` fields).
// Lifetime is managed by the scene, not by IntersectionState.
class Instance;

// Additional opaque types referenced by ShadingState. These are non-owning
// raw pointers in the C++ port — same ownership model as Instance — because
// in Java they are references to scene/server-owned objects whose lifetimes
// outlive any single ShadingState. They will be fully ported in later phases.
class LightServer;
class PhotonStore;
class Shader;
class Modifier;

// LightSample is allocated per-shade in significant volume (~10/SS in Java's
// small workload). The synthetic harness constructs them via std::make_shared,
// so a complete type is required here. Real Sunflow LightSample carries
// position/direction/colors/etc; for alloc fidelity we only need byte size.
class LightSample {
public:
    float pad[8];  // ~32 bytes; matches Java instance footprint roughly
    LightSample() : pad{} {}
};

}}}  // namespace org::sunflow::core

#endif
