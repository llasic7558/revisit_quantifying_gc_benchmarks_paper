#ifndef CPP_SUNFLOW_CORE_INTERSECTION_STATE_HPP
#define CPP_SUNFLOW_CORE_INTERSECTION_STATE_HPP

#include "../sunflow_types.hpp"
#include "forward.hpp"

#include <array>

namespace org { namespace sunflow { namespace core {

// Java's IntersectionState$StackNode is a nested class with package-visible
// fields and a default constructor that zero-initializes them. We promote it
// to a sibling class in org::sunflow::core for cleaner C++ — semantics are
// identical, only the qualified name changes.
class StackNode {
public:
    int   node;
    float near;
    float far;

    StackNode() : node(0), near(0.0f), far(0.0f) {}
};

// Mirrors org.sunflow.core.IntersectionState.
//
// In Java the constructor allocates 130 objects (one StackNode[128] array,
// 128 StackNode instances, one float[13568] array). In C++ we use value-type
// std::array storage so the stack and rstack live in-class — no heap activity
// when an IntersectionState is constructed on the stack or in static storage.
//
// This deliberately diverges from Java's allocation count: it's a constant
// per-thread cost amortized over millions of rays, dwarfed by the per-bounce
// ShadingState allocations which are the actual fidelity target. To match
// Sunflow's actual pooling behavior, callers should use
// `IntersectionState::thread_local_instance()` rather than constructing fresh
// instances per ray.
//
// `instance` and `current` are non-owning raw pointers — Java's null-by-default
// references are managed by the scene's lifetime, not by IntersectionState,
// so a smart pointer would be the wrong ownership model.
class IntersectionState {
public:
    static constexpr int MAX_STACK_SIZE = 128;
    static constexpr int RSTACK_SIZE    = 13568;

    // Package-private fields in Java; public here to match the test access
    // patterns used in the original codebase.
    float u;
    float v;
    Instance* instance;
    int id;
    Instance* current;

    IntersectionState();

    // Returns pointer to first StackNode — closest C++ analogue to Java's
    // `StackNode[] getStack()`, matching the JIT-compiled access pattern.
    StackNode* getStack();

    // Returns 0 if `current` is null, else 64 (mirrors Java exactly).
    int getStackTop() const;

    float* getRobustStack();

    // hit() iff `instance != nullptr`.
    bool hit() const;

    void reset();

    // Java semantics: instance = current; this->id = id; this->u = u; this->v = v;
    void setIntersection(int id_, float u_, float v_);

    // Pooling primitive: returns a reference to a per-thread singleton. The
    // first call on each thread initializes the thread_local — subsequent
    // calls allocate zero. Callers that want Sunflow's actual pooling
    // behavior should use this rather than constructing fresh instances.
    static IntersectionState& thread_local_instance();

private:
    std::array<StackNode, MAX_STACK_SIZE> stack;
    std::array<float, RSTACK_SIZE>        rstack;
};

}}}  // namespace org::sunflow::core

#endif
