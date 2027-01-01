# Blueprint: context_vault.hpp

**Header:** [`include/slabflux/core/context_vault.hpp`](../../../include/slabflux/core/context_vault.hpp) (empty) / [`include/slabflux/pipeline/context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp)

## 1. Architectural Role
Provides compile-time context-to-event association and cache-aligned, non-type-erased tuple storage (`context_vault`) for the pipeline dispatch unroller, eliminating global singletons and hash-map lookups. (`include/slabflux/core/context_vault.hpp` is currently empty; the active implementation is in `include/slabflux/pipeline/context_vault.hpp`.)

## 2. Core Components & API Quick-Reference

- **Context Registration**:
  - `REGISTER_CONTEXT(EventType, ...)` — Specializes `slabflux::core::context_association<EventType>` with `typelist<__VA_ARGS__>` and `has_context = true`.
  - `has_context_v<Event>` — `true` if `Event` has registered contexts, `false` for orphan events.
- **`template <typename... Ctxs> struct context_vault`**:
  - `alignas(64) std::tuple<Ctxs...> storage_`
  - `get<Ctx>()` (`const` and non-`const` overloads constrained by `std::is_same_v<Ctx, Ctxs> || ...`).
  - `get_derived<TargetCtx>()` — Scans `Ctxs...` via `std::index_sequence` for `std::is_base_of_v<TargetCtx, TType> || std::is_same_v<TargetCtx, TType>`.
  - `clear_all()` — Re-initializes `storage_ = std::tuple<Ctxs...>{}`.
- **DAG Context Derivation**:
  - `derive_context_list_t<EventDag>` — Computes `unique_t<concat_t<context_association<Es>::context_type...>>`.
  - `get_context_from_vault<EventBase, Ctx>(Vault& vault)` — Forwards to `vault.template get<Ctx>()`.

## 3. Integration & Constraints
- **Header Location**: Include [`include/slabflux/pipeline/context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp) (or [`include/slabflux/core/pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp)), as [`include/slabflux/core/context_vault.hpp`](../../../include/slabflux/core/context_vault.hpp) is empty.
- **Alignment**: `storage_` is `alignas(64)`.
- **No Type Erasure**: Every context type is resolved statically at compile time via `std::get<Ctx>(storage_)` or index-sequence expansion.
