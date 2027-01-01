# Blueprint: phase_engine.hpp

**Header:** [`include/slabflux/pipeline/phase_engine.hpp`](../../../include/slabflux/pipeline/phase_engine.hpp)

## 1. Architectural Role
Compile-time phase management and mutual-exclusivity guard in `slabflux::core` for the pipeline dispatch unroller. It classifies handlers as class-tagged, signature-tagged, or phase-neutral and filters active handlers for a given `Phase` at compile time.

## 2. Core Components & API Quick-Reference
- **Phase Registration**:
  - `struct default_phase {};`
  - `template <typename PhaseTag> struct phase_registry { static constexpr bool registered = true; };`
  - `REGISTER_PHASE(PhaseType)`: Macro specializing `slabflux::core::phase_registry<PhaseType>`.
- **Handler Phase Detection**:
  - `has_phase_tag<T>` / `has_phase_tag_v<T>`: Detects `typename T::phase_tag`.
  - `has_phase_param<T>` / `has_phase_param_v<T>`: Probes `decltype(&H::on)` (currently evaluates to `true` when `&H::on` is unambiguous).
- **Mutual Exclusivity Guard**:
  - `phase_exclusivity_guard<Handler>` / `phase_exclusive_v<Handler>`: Enforces `!(has_phase_tag_v<Handler> && has_phase_param_v<Handler>)`.
  - `constexpr bool verify_phase_mutual_exclusivity() noexcept` (also imported into `namespace slabflux`).
- **Phase Matching & Filter**:
  - `phase_match_class<Handler, Phase>`: True when `std::is_same_v<typename Handler::phase_tag, Phase>`.
  - `phase_match_signature<Handler, Phase>`: True when `has_phase_param_v<Handler>` is true.
  - `phase_neutral<Handler>`: True when neither `phase_tag` nor phase parameter is present.
  - `phase_filter<Handler>::accept<Phase>()`: `static_assert`s mutual exclusivity and `phase_registry<Phase>::registered`, returning `class_match || signature_match || neutral`.

## 3. Integration & Constraints
- **Compile-Time Only**: All checks and filters evaluate via `constexpr` and `static_assert`; no runtime state or overhead.
- **Ambiguity Note**: `has_phase_param` inspects `&H::on`, so handlers with overloaded `on` member functions do not match `std::void_t<decltype(&H::on)>` and fall through as `false`.
- **Header**: [`include/slabflux/pipeline/phase_engine.hpp`](../../../include/slabflux/pipeline/phase_engine.hpp)
- **Sibling Docs**: [foundation_phase_engine.md](../pipeline/foundation_phase_engine.md), [phase_engine.md](../pipeline/phase_engine.md), [blueprint_pipeline.md](./blueprint_pipeline.md), [blueprint_dispatch_unroller.md](./blueprint_dispatch_unroller.md)
