# Foundation: phase_engine.hpp

**Header:** [`include/slabflux/pipeline/phase_engine.hpp`](../../../include/slabflux/pipeline/phase_engine.hpp)

## 1. Theoretical & Hardware Foundation
In multi-phase event pipelines (e.g., initialization, hot-path execution, teardown), branching on runtime phase enums inside every handler invocation wastes branch-predictor capacity and prevents dead-code elimination. `phase_engine.hpp` moves phase filtering to compile time:
- **Tag-Based Phase Registry:** Phases are empty tag types (such as `default_phase`) registered via `phase_registry<PhaseTag>` (specialized by `REGISTER_PHASE(PhaseType)`).
- **Static Mutual Exclusivity Guard:** A handler may bind to a phase either at the class level (`using phase_tag = PhaseX;`, detected by `has_phase_tag_v<T>`) or via a signature-level phase parameter (detected by `has_phase_param_v<T>`). `phase_exclusivity_guard<Handler>` and `verify_phase_mutual_exclusivity<Handler>()` enforce `!(has_phase_tag_v<Handler> && has_phase_param_v<Handler>)` via `static_assert` inside `phase_filter<Handler>::accept<Phase>()`.
- **Zero-Cost Compile-Time Filtering:** `phase_filter<Handler>::accept<Phase>()` evaluates `class_match || signature_match || neutral` as a `constexpr bool`. Unmatched handlers are pruned via `if constexpr` in `dispatch_unroller.hpp`, emitting zero machine instructions for inactive phases. (Note: `has_phase_param<H>` currently serves as a placeholder that evaluates to `true` whenever `&H::on` is well-formed.)

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/pipeline/phase_engine.hpp`](../../../include/slabflux/pipeline/phase_engine.hpp)
- **Dependencies:** [`include/slabflux/pipeline/typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp).
- **Verified Symbols & Invariants:**
  - `slabflux::core::default_phase`, `phase_registry<PhaseTag>`, `REGISTER_PHASE(PhaseType)`
  - `slabflux::core::has_phase_tag<T>`, `has_phase_tag_v<T>`, `has_phase_param<T>`, `has_phase_param_v<T>`
  - `slabflux::core::phase_exclusivity_guard<Handler>`, `phase_exclusive_v<Handler>`, `verify_phase_mutual_exclusivity<Handler>()` (re-exported as `slabflux::verify_phase_mutual_exclusivity`)
  - `slabflux::core::phase_match_class<Handler, Phase>`, `phase_match_signature<Handler, Phase>`, `phase_neutral<Handler>`
  - `slabflux::core::phase_filter<Handler>::accept<Phase>()`

## 3. References
1. **Gamma, E., et al.** (1994). *Design Patterns: Elements of Reusable Object-Oriented Software*. (State pattern optimizations and compile-time transitions).
