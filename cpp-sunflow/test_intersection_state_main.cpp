#include "core/intersection_state.hpp"
#include "alloc_track.hpp"

#include <cmath>
#include <cstdio>

// `Instance` is forward-declared in core/forward.hpp but not yet ported. Give
// it a complete (empty) type at test scope so we can take a real address for
// `current` — strictly test-only; production code holds Instance* opaquely.
namespace org { namespace sunflow { namespace core {
class Instance {};
}}}

using org::sunflow::core::IntersectionState;
using org::sunflow::core::StackNode;
using org::sunflow::core::Instance;

static int failures = 0;

static bool nearly(float a, float b, float eps = 1e-6f) {
    return std::fabs(a - b) <= eps;
}

static void check(bool cond, const char* label) {
    if (!cond) {
        std::fprintf(stderr, "FAIL [%s]\n", label);
        ++failures;
    }
}

int main() {
    // ---- numerical / behavioral correctness -------------------------------

    // Fresh instance — `current` and `instance` null, hit() false, stack top 0.
    {
        IntersectionState s;
        check(!s.hit(), "fresh: hit() == false");
        check(s.getStackTop() == 0, "fresh: getStackTop() == 0 (current is null)");
        check(s.instance == nullptr, "fresh: instance == nullptr");
        check(s.current == nullptr, "fresh: current == nullptr");
        check(s.id == 0, "fresh: id == 0");
        check(nearly(s.u, 0.0f) && nearly(s.v, 0.0f), "fresh: u, v == 0");
    }

    // setIntersection with current == null still copies u/v/id, but instance
    // stays null because instance = current.
    {
        IntersectionState s;
        s.setIntersection(7, 0.3f, 0.7f);
        check(s.id == 7, "setIntersection: id");
        check(nearly(s.u, 0.3f), "setIntersection: u");
        check(nearly(s.v, 0.7f), "setIntersection: v");
        check(s.instance == nullptr, "setIntersection w/ null current: instance stays null");
        check(!s.hit(), "setIntersection w/ null current: hit() == false");
    }

    // With current set, getStackTop returns 64, setIntersection latches
    // instance = current, hit() flips true.
    {
        IntersectionState s;
        static Instance fake;
        s.current = &fake;
        check(s.getStackTop() == 64, "non-null current: getStackTop() == 64");

        s.setIntersection(11, 0.25f, 0.5f);
        check(s.instance == s.current, "setIntersection: instance latched to current");
        check(s.instance == &fake, "setIntersection: instance points at fake");
        check(s.hit(), "setIntersection w/ current: hit() == true");
        check(s.id == 11 && nearly(s.u, 0.25f) && nearly(s.v, 0.5f),
              "setIntersection w/ current: id/u/v");

        s.reset();
        check(!s.hit(), "reset: hit false");
        check(s.instance == nullptr && s.current == nullptr, "reset: clears instance/current");
        check(s.id == 0 && nearly(s.u, 0.0f) && nearly(s.v, 0.0f), "reset: clears id/u/v");
    }

    // Stack is real backing storage (writes persist across getStack calls).
    {
        IntersectionState s;
        StackNode* st = s.getStack();
        st[0].node = 42;
        st[0].near = 1.5f;
        st[0].far  = 9.0f;
        st[127].node = 99;

        StackNode* st2 = s.getStack();
        check(st2 == st, "getStack returns stable pointer");
        check(st2[0].node == 42, "stack[0].node persists");
        check(nearly(st2[0].near, 1.5f), "stack[0].near persists");
        check(nearly(st2[0].far, 9.0f), "stack[0].far persists");
        check(st2[127].node == 99, "stack[127].node persists (last slot)");
    }

    // Stack initial values are zero (StackNode default ctor).
    {
        IntersectionState s;
        StackNode* st = s.getStack();
        bool all_zero = true;
        for (int i = 0; i < IntersectionState::MAX_STACK_SIZE; ++i) {
            if (st[i].node != 0 || st[i].near != 0.0f || st[i].far != 0.0f) {
                all_zero = false;
                break;
            }
        }
        check(all_zero, "fresh stack: all StackNodes zero-initialized");
    }

    // rstack is real backing storage.
    {
        IntersectionState s;
        float* r = s.getRobustStack();
        r[0]     = 3.14f;
        r[13567] = 2.71f;
        float* r2 = s.getRobustStack();
        check(r2 == r, "getRobustStack returns stable pointer");
        check(nearly(r2[0], 3.14f), "rstack[0] persists");
        check(nearly(r2[13567], 2.71f), "rstack[last] persists");
    }

    // rstack initial values are zero.
    {
        IntersectionState s;
        float* r = s.getRobustStack();
        bool all_zero = true;
        for (int i = 0; i < IntersectionState::RSTACK_SIZE; ++i) {
            if (r[i] != 0.0f) { all_zero = false; break; }
        }
        check(all_zero, "fresh rstack: all floats zero-initialized");
    }

    // Compile-time constants match the Java spec.
    check(IntersectionState::MAX_STACK_SIZE == 128, "MAX_STACK_SIZE == 128");
    check(IntersectionState::RSTACK_SIZE == 13568, "RSTACK_SIZE == 13568");

    // ---- allocation behavior ----------------------------------------------

    track_allocs = 1;

    // Stack-local IntersectionState + N setIntersection calls: zero allocs.
    {
        IntersectionState s;
        static Instance fake;
        s.current = &fake;

        long base = alloc_count.load();
        for (int i = 0; i < 1000; ++i) {
            s.setIntersection(i, static_cast<float>(i) * 0.001f,
                                  static_cast<float>(i) * 0.002f);
        }
        long delta = alloc_count.load() - base;
        check(delta == 0, "1000 x setIntersection on stack-local IntersectionState: 0 allocs");
    }

    // getStack / getRobustStack / getStackTop / hit: zero allocs.
    {
        IntersectionState s;
        long base = alloc_count.load();
        for (int i = 0; i < 1000; ++i) {
            StackNode* st = s.getStack();
            float*     r  = s.getRobustStack();
            int        top = s.getStackTop();
            bool       h   = s.hit();
            // Touch results so the optimizer can't elide the calls.
            st[0].node ^= top;
            r[0] += h ? 0.0f : 0.0f;
        }
        long delta = alloc_count.load() - base;
        check(delta == 0, "1000 x accessor calls: 0 allocs");
    }

    // thread_local_instance: same instance returned each call; 0 allocs from
    // the second call onward (the very first call on a thread may pay a
    // one-time __cxa_guard cost that we don't assert against).
    {
        // Warm up — first call may or may not touch the heap depending on
        // libc++ guard-variable initialization. Subsequent calls must not.
        IntersectionState& warmup = IntersectionState::thread_local_instance();
        (void)warmup;

        long base = alloc_count.load();
        IntersectionState& tls1 = IntersectionState::thread_local_instance();
        IntersectionState& tls2 = IntersectionState::thread_local_instance();
        long delta = alloc_count.load() - base;
        check(&tls1 == &tls2, "thread_local_instance: same address each call");
        check(delta == 0, "thread_local_instance: 0 allocs after warm-up");
    }

    // 1000 setIntersection calls on thread_local instance: 0 allocs.
    {
        IntersectionState& tls = IntersectionState::thread_local_instance();
        static Instance fake;
        tls.current = &fake;

        long base = alloc_count.load();
        for (int i = 0; i < 1000; ++i) {
            tls.setIntersection(i, 0.1f, 0.2f);
        }
        long delta = alloc_count.load() - base;
        check(delta == 0, "1000 x setIntersection on thread_local_instance: 0 allocs");
    }

    track_allocs = 0;

    std::fprintf(stderr, "IntersectionState alloc-stats:\n");
    print_alloc_stats(stderr);

    if (failures) {
        std::fprintf(stderr, "%d IntersectionState failures\n", failures);
        return 1;
    }
    std::fprintf(stderr, "All IntersectionState tests passed\n");
    return 0;
}
