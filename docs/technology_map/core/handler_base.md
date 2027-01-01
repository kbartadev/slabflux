# SlabFlux Core: Handler Contract, DAG Expansion & Phase Traits

## 1. Architectural Overview
Modeling pipeline handlers with virtual base classes (`virtual void on_event(...)`) forces indirect vtable calls, prevents cross-handler inlining, and pushes execution ordering and phase filtering into runtime overhead. To eliminate virtual-dispatch overhead, SlabFlux defines a compile-time metadata contract in `slabflux::core` (with reflection hooks in `slabflux::reflection`) that `pipeline<Handlers...>` ([`pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp)) consumes to build handler type DAGs, resolve execution priority, enforce phase exclusivity, and bind exact `on(...)` signatures at compile time.

There is no `handler_base` class or `handler_base.hpp` in `include/slabflux/`. Instead, engineers author plain structs or classes whose hierarchy, priority, and phase metadata are extracted non-intrusively via [`ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp), [`inverse_priority.hpp`](../../../include/slabflux/pipeline/inverse_priority.hpp), [`phase_engine.hpp`](../../../include/slabflux/pipeline/phase_engine.hpp), and [`signature_router.hpp`](../../../include/slabflux/pipeline/signature_router.hpp), using type traits such as `ancestors_t`, `priority`, `phase_engine`, and `signature_router`.

## 2. Data Structures, Memory Layout & Alignment
- **Typelist Algebra** ([`typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp)): Compile-time `typelist<Ts...>` container with zero runtime footprint.
- **Priority Tag** ([`inverse_priority.hpp`](../../../include/slabflux/pipeline/inverse_priority.hpp)):
  - `template <std::size_t N> struct priority { static constexpr std::size_t value = N; };`
- **Phase Tags** ([`phase_engine.hpp`](../../../include/slabflux/pipeline/phase_engine.hpp)):
  - `struct default_phase {};`
  - `template <typename PhaseTag> struct phase_registry { static constexpr bool registered = true; };`

## 3. Algorithms, Concurrency & Invariants
- **Parent & Ancestor Resolution (`parents_of_t<T>`, `ancestors_t<T>`):**
  - Resolves parent typelists using a fallback chain: first `T::parents`, then `slabflux::reflection::meta_traits<T>::parents`, and otherwise an empty `typelist<>`. External list templates are normalized to `slabflux::core::typelist<Ts...>` via `normalize_list_t`.
  - `ancestors_t<T>` recursively computes `unique_t<concat_t<typelist<T>, ancestors(parents(T))>>`.
- **Inverse Priority Ordering (`priority_value<T>`, `effective_priority<T>`):**
  - Extracts `T::priority::value` if `T::priority` is defined; otherwise defaults to `std::numeric_limits<std::size_t>::max()`.
  - Topological sorting orders types by `descendant_count` descending (ancestors/more-connected nodes first) and `effective_priority` ascending (smaller priority number first).
- **Phase Management & Mutual Exclusivity (`phase_engine.hpp`):**
  - Supports class-level phase declaration (`using phase_tag = MyPhase;`, detected via `has_phase_tag_v<T>`) and signature-level phase parameters (`has_phase_param_v<T>`).
  - `phase_exclusivity_guard<Handler>::ok` (`phase_exclusive_v<Handler>`) enforces that a handler does not mix class-level `phase_tag` with signature-level phase parameters.
- **Signature Probing (`signature_router.hpp`):**
  - Uses `static_cast` member-function pointer SFINAE traits (`has_on_ref_ctx_void`, `has_on_ref_ctx_bool`, `has_on_cref_ctx_void`, `has_on_cref_ctx_bool`, `has_on_ptr_void`, `has_on_ptr_bool`, `has_on_cptr_void`, `has_on_cptr_bool`, `has_on_ref_void`, `has_on_ref_bool`, `has_on_cref_void`, `has_on_cref_bool`) to match exact `on(...)` signatures without instantiating unconstrained template overloads.
  - `bool` return values indicate pipeline halt (`true` halts dispatch); `void` return values always continue (`false`).

## 4. Public API & Usage
- **Handler Metadata Declarations:**
  - Optional `using parents = slabflux::core::typelist<ParentA, ...>;` (or `slabflux::reflection::meta_traits<T>::parents`).
  - Optional `using priority = slabflux::core::priority<N>;`.
  - Optional `using phase_tag = MyPhase;` (registered via `REGISTER_PHASE(MyPhase)`).
  - One or more `on(...)` member functions accepting `(Event&, Ctx&)`, `(const Event&, Ctx&)`, `(Event*)`, `(const Event*)`, `(Event&)`, or `(const Event&)` returning `void` or `bool`.
- **Compile-Time Traits:**
  - `parents_of_t<T>`, `ancestors_t<T>` ([`ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp))
  - `priority<N>`, `has_priority_v<T>`, `priority_value<T>`, `effective_priority<T>` ([`inverse_priority.hpp`](../../../include/slabflux/pipeline/inverse_priority.hpp))
  - `REGISTER_PHASE(PhaseType)`, `has_phase_tag_v<T>`, `phase_exclusive_v<Handler>`, `verify_phase_mutual_exclusivity<Handler>()` ([`phase_engine.hpp`](../../../include/slabflux/pipeline/phase_engine.hpp))
  - `has_on_v<H>` ([`signature_router.hpp`](../../../include/slabflux/pipeline/signature_router.hpp))

## 5. Linked Headers & Related Docs
- [`include/slabflux/core/pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp)
- [`include/slabflux/pipeline/ancestor_expansion.hpp`](../../../include/slabflux/pipeline/ancestor_expansion.hpp)
- [`include/slabflux/pipeline/inverse_priority.hpp`](../../../include/slabflux/pipeline/inverse_priority.hpp)
- [`include/slabflux/pipeline/phase_engine.hpp`](../../../include/slabflux/pipeline/phase_engine.hpp)
- [`include/slabflux/pipeline/signature_router.hpp`](../../../include/slabflux/pipeline/signature_router.hpp)
- [`include/slabflux/pipeline/typelist_algebra.hpp`](../../../include/slabflux/pipeline/typelist_algebra.hpp)
- Related: [Dispatcher](dispatcher.md)
