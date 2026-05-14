# cpp-lusearch — Port Policy

**For every Lucene class in `REACHABLE_SET.md`, decide per method: fully port, stub, or skip. This document sets the policy.**

## Hot vs cold classification

A **method** is hot if it has ≥ 10 execution samples in `profiling/method-sample-lucene.txt`. Otherwise it is cold.

A **class** is hot if any of its methods is hot.

## Porting policy

**Rule 1 — Hot method: port it fully.**
- Algorithm body transliterated from upstream Lucene 9.x Java source (not from `c-lusearch/` — c-lusearch's algorithms are a simplified BM25, not the Lucene pipeline).
- `shared_ptr` for all heap-allocated object references per the design brief §7.
- Virtual stays virtual. No `final`.
- Must produce byte-compatible output relative to Java Lucene for all inputs exercised by DaCapo lusearch default.

**Rule 2 — Cold method on a hot class: stub with minimal implementation.**
- A reasonable "default" body that the Java class would accept. Example: a `getBoost()` that returns `1.0f` when the Java default is `1.0f`.
- Must not throw — cold methods are still callable on the validation path; they just don't dominate.
- If a stub turns out to be wrong (validation fails because a cold method actually matters at default size), promote it to Rule 1 in the phase that discovers the breakage.

**Rule 3 — Cold method on a hot class where the Java default behavior is complex: minimal-throw stub.**
- `throw std::runtime_error("<Class>::<method>: cold path not ported; see PORT_POLICY.md rule 3")`.
- Use when a "reasonable default" isn't cheap. The throw tells the implementer the stub was hit and must be promoted.
- Must not be used on a method that might be called from the hot path silently — use Rule 2 there.

**Rule 4 — Class not in `REACHABLE_SET.md`: skip.**
- Do not port. If a future phase finds such a class referenced from a hot-method signature (e.g. a parameter type), either inline-substitute (replace the type with a simpler one) or promote the class to "skip → stub" — either way, update `REACHABLE_SET.md` in the same commit.

## Threshold rationale

Why 10 samples (≈ 200ms of CPU time)?

- JFR's default execution sample rate is 20ms.
- A default-size DaCapo lusearch run is ~15–30s.
- 10 samples is ~1/3% of the run — easily resolved from noise.
- Below 10: could be JIT warmup, startup code, or one-shot paths. Cold.

Adjust the threshold later only if Phase 5+ finds too many methods stubbed (↓ threshold) or too many ported that don't matter (↑ threshold).

## When to revisit

Every phase's implementation plan references this policy. If a phase finds:
- A stub (Rule 2 or 3) is actually called with Rule 1 frequency → promote the method.
- A ported method (Rule 1) is actually cold at default → note in the phase-complete report; consider demotion.
- A class in the hot list turns out to have all-cold methods at the observed sample resolution → note; still port per Rule 1 because the class is hot by definition.

## Paper disclosure

The paper's methods section discloses this policy explicitly:

> "Lucene classes reachable from DaCapo lusearch at default size are ported according to a hot-method threshold (≥ 10 JFR execution samples at 20ms intervals). Hot methods are transliterated from Java; cold methods on hot classes are stubbed with minimal defaults or minimal-throw assertions; classes not reached by any sample are not ported. This scoping is documented per-class in `cpp-lusearch/REACHABLE_SET.md`."
