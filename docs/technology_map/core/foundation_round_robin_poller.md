# Foundation: round_robin_poller.hpp

**Header:** [`include/slabflux/bridge/round_robin_poller.hpp`](../../../include/slabflux/bridge/round_robin_poller.hpp)

## 1. Theoretical & Hardware Foundation

Fan-in multiplexing aggregates multiple independent upstream producer conduits into a single downstream consumer thread while enforcing bounded service fairness:

- **Starvation-Free Round-Robin Rotation:** A fixed-priority poller that always scans from slot `0` can starve higher-indexed inputs whenever slot `0` is saturated. Advancing the starting cursor only after a successful pop (`next_ = (idx + 1 == NumInputs) ? 0 : idx + 1`) guarantees that every bound conduit is visited in bounded order across cycles.
- **Cache-Line Isolation:** Both the `round_robin_poller` class and its mutable `next_` cursor are `alignas(64)` to isolate the rotating cursor onto its own 64-byte L1 cache line and prevent false-sharing Request-For-Ownership (RFO) stalls with adjacent structures.
- **Static Type Erasure Without Virtual Dispatch:** Storing a raw `void*` alongside a stateless function pointer (`bool (*pop_fn)(void*, T*&)`) avoids `std::function` heap allocations and vtable indirection while supporting heterogeneous conduit types that expose `try_pop(T*&)`.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/bridge/round_robin_poller.hpp`](../../../include/slabflux/bridge/round_robin_poller.hpp)
- **Primary Template:** `slabflux::bridge::round_robin_poller<T, NumInputs>` (`alignas(64)`)
  - **Internal State:** Fixed array `slot inputs_[NumInputs]{}` (each `slot` holds `void* conduit_ptr` and `bool (*pop_fn)(void*, T*&)`) and `alignas(64) std::size_t next_{0}`.
  - **`bind_track(std::size_t index, Conduit& conduit) noexcept`:** Binds a conduit at `index < NumInputs`, capturing a non-capturing lambda that invokes `static_cast<Conduit*>(c)->try_pop(out)`.
  - **`[[nodiscard]] SLAB_HOT T* poll() noexcept`:** Annotated with `SLAB_HOT` and `SLAB_FLAT_PATH`. Scans up to `NumInputs` slots starting from `next_`, wrapping with `(idx + 1 == NumInputs) ? 0 : idx + 1`. On the first successful `pop_fn` call, updates `next_` and returns the popped `T*`; returns `nullptr` if all inputs are empty.

## 3. References

1. Tanenbaum, Andrew S., and Bos, Herbert. *Modern Operating Systems*, Prentice Hall.
