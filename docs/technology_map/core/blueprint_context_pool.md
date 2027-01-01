# Blueprint: context_vault.hpp (Ephemeral Context Storage)

**Headers:** [`include/slabflux/core/context_vault.hpp`](../../../include/slabflux/core/context_vault.hpp) (empty), [`include/slabflux/pipeline/context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp)

## 1. Architectural Role
Replaces heap-allocated dictionary lookups with compile-time, stack-resident tuple storage for ephemeral handler contexts. Note that `include/slabflux/core/context_vault.hpp` is currently an empty file; the actual implementation lives in `include/slabflux/pipeline/context_vault.hpp` and is pulled in by `include/slabflux/core/pipeline.hpp`.

## 2. Core Components & API Quick-Reference

- **`slabflux::reflection::context_association<T>` & `slabflux::core::context_association<Event>`**:
  - Default mapping: `context_type = typelist<>`, `static constexpr bool has_context = false`.
  - Helper variable template: `has_context_v<Event>`.
- **`REGISTER_CONTEXT(EventType, ...)` macro**:
  - Specializes `slabflux::core::context_association<EventType>` with `using context_type = ::slabflux::core::typelist<__VA_ARGS__>;` and `has_context = true`.
- **`template <typename... Ctxs> struct context_vault`** (aliased into `namespace slabflux`):
  - `alignas(64) std::tuple<Ctxs...> storage_`
  - `constexpr context_vault() noexcept = default`
  - `template <typename Ctx> requires (std::is_same_v<Ctx, Ctxs> || ...) Ctx& get() noexcept` (and `const` overload)
  - `template <typename TargetCtx> requires ((std::is_base_of_v<TargetCtx, Ctxs> || std::is_same_v<TargetCtx, Ctxs>) || ...) TargetCtx& get_derived() noexcept`
  - `constexpr void clear_all() noexcept` — Resets `storage_` via `std::tuple<Ctxs...>{}`.
- **DAG Derivation & Hook**:
  - `derive_context_list<typelist<Es...>>` / `derive_context_list_t<EventDag>` — Concatenates and deduplicates (`unique_t`) `context_association<Es>::context_type`.
  - `template <typename EventBase, typename Ctx, typename Vault> Ctx& get_context_from_vault(Vault& vault) noexcept` — Returns `vault.template get<Ctx>()`.

## 3. Integration & Constraints
- **Cache Alignment**: `storage_` is `alignas(64)` to keep hot context fields aligned to L1 cache lines.
- **Zero-Allocation**: All context types are stored by value inside `std::tuple<Ctxs...>` and reset in-place via `clear_all()`.
- **Headers**:
  - [`include/slabflux/core/context_vault.hpp`](../../../include/slabflux/core/context_vault.hpp) (empty)
  - [`include/slabflux/pipeline/context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp)
