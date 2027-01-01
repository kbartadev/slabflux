# SlabFlux Supplemental: Session Matrix ([`slabflux/supplemental/session_matrix.hpp`](../../../include/slabflux/supplemental/session_matrix.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Managing per-session state in multi-session pipelines (such as concurrent UDP streams) with `std::unordered_map` or dynamically allocated session objects introduces heap allocation jitter, hash-bucket pointer chasing, and lock contention on the hot path—while sharing a single global context risks cross-session state interleaving.
- **What It Is For & Where It Fits:** `session_matrix.hpp` provides a cache-line-aligned (`alignas(64)`), compile-time allocated array of `core::context_vault` instances (`session_matrix`) indexed in O(1) via a power-of-two bitmask (`ev.session_id & (Capacity - 1)`), with automatic compile-time fallback to `sessions_[0]` for global events without `session_id`. It integrates with the Cartesian Pipeline to isolate per-session state without heap allocations or branching overhead.

## 1. Architectural Overview
Namespace: `slabflux::supplemental`

`session_matrix.hpp` provides an O(1), compile-time allocated session context store (`session_matrix`) for isolating concurrent sessions without dynamic heap allocation. By pre-allocating a fixed-size `std::array` of `core::context_vault` instances and indexing via a power-of-two bitmask (`session_id & (Capacity - 1)`), it prevents cross-session state interleaving (such as UDP packet interleaving) and integrates directly with the Cartesian Pipeline via C++20 `requires`-expression duck-typing.

## 2. Data Structures, Memory Layout & Alignment
- **Type Trait Helper (`vault_from_list`)**:
  - `template <typename List> struct vault_from_list;`
  - Specialization `template <typename... Ctxs> struct vault_from_list<typelist<Ctxs...>>` defines `using type = core::context_vault<Ctxs...>;`.
- **`template <typename ContextList, size_t Capacity = 65536> class alignas(64) session_matrix`**:
  - Cache-line aligned (`alignas(64)`).
  - **Compile-Time Constraint**: `static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of 2");`.
  - `using VaultType = typename vault_from_list<ContextList>::type;`
  - `std::array<VaultType, Capacity> sessions_{};`: Compile-time allocated array of `Capacity` context vaults (default `65536` slots).

## 3. Algorithms, Concurrency & Invariants
- **O(1) Branchless Bitmask Routing (`get(const Ev& ev)`)**:
  - Uses `if constexpr (requires { ev.session_id; })` at compile time:
    - If `Ev` has a `session_id` member, routes to `sessions_[ev.session_id & (Capacity - 1)].template get<Ctx>()`.
    - Otherwise (global events without `session_id`), falls back to the master vault at `sessions_[0].template get<Ctx>()`.
- **Direct Session Access & Reset**:
  - `get_session(uint64_t session_id)` returns a reference to `sessions_[session_id & (Capacity - 1)]`.
  - `clear_session(uint64_t session_id)` invokes `.clear_all()` on `sessions_[session_id & (Capacity - 1)]`.
- **Collision & Concurrency Invariants**:
  - Because indexing uses `session_id & (Capacity - 1)`, callers must ensure active `session_id` values do not collide modulo `Capacity` (e.g., `65536` concurrent slots).
  - All lookup and clear operations are `SLAB_FORCE_INLINE` and `noexcept`.

## 4. Public API & Signatures
```cpp
namespace slabflux::supplemental {

template <typename List> struct vault_from_list;

template <typename... Ctxs>
struct vault_from_list<typelist<Ctxs...>> {
    using type = core::context_vault<Ctxs...>;
};

template <typename ContextList, size_t Capacity = 65536>
class alignas(64) session_matrix {
public:
    template <typename Ctx, typename Ev>
    SLAB_FORCE_INLINE Ctx& get(const Ev& ev) noexcept;

    SLAB_FORCE_INLINE VaultType& get_session(uint64_t session_id) noexcept;
    SLAB_FORCE_INLINE void clear_session(uint64_t session_id) noexcept;
};

} // namespace slabflux::supplemental
```
- **`get<Ctx>(const Ev& ev)`**: Returns `Ctx&` for `ev.session_id & (Capacity - 1)` if `ev.session_id` exists, or `sessions_[0]` otherwise (`noexcept`).
- **`get_session(uint64_t session_id)`**: Returns `VaultType&` for the masked session slot (`noexcept`).
- **`clear_session(uint64_t session_id)`**: Calls `clear_all()` on the masked session vault (`noexcept`).

## 5. Internal Dependencies
- [`slabflux/pipeline/context_vault.hpp`](../../../include/slabflux/pipeline/context_vault.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
