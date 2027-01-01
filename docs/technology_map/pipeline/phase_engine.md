# SlabFlux Pipeline: Phase Engine ([`slabflux/pipeline/phase_engine.hpp`](../../../include/slabflux/pipeline/phase_engine.hpp))

## 1. Architectural Overview
Trading and real-time pipelines operate in distinct temporal phases (e.g., Pre-Market vs. Continuous Trading). Checking operational phases with runtime `if`/`switch` branches or virtual state flags inside the hot dispatch loop adds branch misprediction penalties and keeps inactive handlers in the execution path, while mixing class-level phase tags with signature-level phase bindings creates ambiguous handler lifecycles if not caught early.

`phase_engine` (`slabflux::core`, with `slabflux::verify_phase_mutual_exclusivity` imported into `namespace slabflux`) provides compile-time phase registration (`REGISTER_PHASE`), mutual-exclusivity validation (`verify_phase_mutual_exclusivity`), and a `constexpr` `phase_filter<Handler>::accept<Phase>()` predicate. Built on `typelist_algebra` and consumed downstream by `dispatch_unroller`, it eliminates inactive handlers from the pipeline entirely at compile time with zero runtime overhead.

## 2. Data Structures, Memory Layout & Alignment
All constructs are compile-time traits and `constexpr` predicates with zero runtime memory overhead:
- `struct default_phase {}` — Default phase tag type.
- `template <typename PhaseTag> struct phase_registry` — Phase registration trait (`static constexpr bool registered = true`), specialized via `REGISTER_PHASE(PhaseType)`.
- `has_phase_tag<T>` / `has_phase_tag_v<T>` — SFINAE trait detecting `typename T::phase_tag`.
- `has_phase_param<T>` / `has_phase_param_v<T>` — Probes `&H::on` (currently evaluates to `true` when `&H::on` is well-formed, serving as a placeholder for refined phase-parameter probing).
- `phase_exclusivity_guard<Handler>` / `phase_exclusive_v<Handler>` — Ensures a handler does not simultaneously declare both `phase_tag` and a signature-level phase parameter (`!(has_phase_tag_v<Handler> && has_phase_param_v<Handler>)`).
- `phase_match_class<Handler, Phase>` — True when `Handler::phase_tag` is `std::is_same_v` with `Phase`.
- `phase_match_signature<Handler, Phase>` — True when `has_phase_param_v<Handler>` is true.
- `phase_neutral<Handler>` — True when neither `has_phase_tag_v<Handler>` nor `has_phase_param_v<Handler>` is true.
- `template <typename Handler> struct phase_filter` — Provides `template <typename Phase> static constexpr bool accept()`.

## 3. Algorithms, Concurrency & Invariants
- **Mutual Exclusivity Enforcement**: `phase_filter<Handler>::accept<Phase>()` enforces `static_assert(verify_phase_mutual_exclusivity<Handler>(), ...)` to reject handlers mixing class-level `phase_tag` and signature-level phase parameters.
- **Registry Check**: Enforces `static_assert(phase_registry<Phase>::registered, ...)` for the target `Phase`.
- **Zero-Cost Filtering**: Returns `class_match || signature_match || neutral` as a `constexpr bool`. Class-tagged handlers execute only in their matching `Phase`, signature-bound handlers execute in `Phase`, and neutral handlers execute in all phases.

## 4. Public API & Signatures
```cpp
#define REGISTER_PHASE(PhaseType) ...

namespace slabflux::core {
    struct default_phase {};
    template <typename PhaseTag> struct phase_registry;
    template <typename T> inline constexpr bool has_phase_tag_v;
    template <typename T> inline constexpr bool has_phase_param_v;
    template <typename Handler> inline constexpr bool phase_exclusive_v;

    template <typename Handler>
    constexpr bool verify_phase_mutual_exclusivity() noexcept;

    template <typename Handler>
    struct phase_filter {
        template <typename Phase>
        static constexpr bool accept();
    };
}

namespace slabflux {
    using core::verify_phase_mutual_exclusivity;
}
```

## 5. Internal Dependencies
- [`slabflux/pipeline/typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp)
