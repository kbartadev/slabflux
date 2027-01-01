# Foundation: Pendulum SPSC Conduit ([`slabflux/core/pendulum_spsc_conduit.hpp`](../../../include/slabflux/core/pendulum_spsc_conduit.hpp))

## 1. Theoretical & Hardware Foundation
Traditional Single-Producer Single-Consumer (SPSC) ring buffers traverse a circular buffer monotonically and wrap from `Capacity - 1` back to `0`. That discontinuity disrupts linear stride detection in hardware spatial prefetchers and introduces shared head/tail index traffic if cursors are not carefully isolated.

The `pendulum_spsc_conduit` replaces modular wrap-around with a **boustrophedon (oscillating) traversal**:
- **Bidirectional Linear Stride**: Producer and consumer each step forward from `0` to `Capacity - 1`, reverse stride from `+1` to `-1` (landing on `Capacity - 2`), step backward to `0`, and reverse stride back to `+1` (landing on `1`). This requires `Capacity >= 3` so the two endpoints do not collapse onto the same cache line.
- **Zero Shared Cursor Metadata**: There are no shared `head` or `tail` atomics. Synchronization is carried directly in the `std::atomic<T*>` slot array: `nullptr` represents an empty slot and a non-null `T*` represents a published payload.
- **Cache-Line Isolation & Acquire/Release Ordering**: Producer state (`p_state_`) and consumer state (`c_state_`) are separated onto distinct `CACHE_LINE_SIZE`-aligned boundaries (`alignas(CACHE_LINE_SIZE)`), eliminating false sharing on cursor updates. `try_push` loads the target slot with `std::memory_order_acquire` and publishes with `std::memory_order_release`; `try_pop` loads with `std::memory_order_acquire` and resets the slot to `nullptr` with `std::memory_order_release`. Both operations are wait-free and CAS-free.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/pendulum_spsc_conduit.hpp`](../../../include/slabflux/core/pendulum_spsc_conduit.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::core::pendulum_spsc_conduit<T, Capacity>` (`alignas(CACHE_LINE_SIZE)`), enforcing `static_assert(Capacity >= 3, ...)`.
  - `slots_[Capacity]`: `alignas(CACHE_LINE_SIZE) std::atomic<T*>`, initialized to `nullptr` with `std::memory_order_relaxed` in the constructor.
  - `cursor_state`: `alignas(CACHE_LINE_SIZE)` struct holding `std::ptrdiff_t index{0}` and `std::ptrdiff_t stride{1}` for `p_state_` and `c_state_`.
  - `advance(cursor_state&)`: `constexpr` boustrophedon step reversing `stride` at `Capacity` (`index = Capacity - 2`) and `-1` (`index = 1`).
  - `try_push(T* payload)` / `try_pop(T*& out_payload)`: non-blocking, CAS-free slot handoff using `acquire`/`release` memory ordering.

## 3. References
1. **Jouppi, N. P.** (1990). *Improving Direct-Mapped Cache Performance by the Addition of a Small Fully-Associative Cache and Prefetch Buffers*. ISCA.
2. **Patterson, D. A., & Hennessy, J. L.** (2013). *Computer Architecture: A Quantitative Approach*. Morgan Kaufmann.
