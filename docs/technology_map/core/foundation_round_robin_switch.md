# Foundation: round_robin_switch.hpp

**Header:** [`include/slabflux/bridge/round_robin_switch.hpp`](../../../include/slabflux/bridge/round_robin_switch.hpp)

## 1. Theoretical & Hardware Foundation

Deterministic fan-out load balancing distributes work items from a single producer across multiple downstream worker conduits in O(1) amortized time:

- **Zero-Copy Pointer Routing:** Moving raw pointers (`T*`) rather than copying payload objects keeps per-hop routing cost independent of payload size and avoids touching payload cache lines on the switching core.
- **Backpressure Spillover & Conditional Wraparound:** Starting each `route()` attempt at the cursor `next_` after the previous successful dispatch spreads load evenly across downstream conduits. If a target conduit is full (`try_push` returns `false`), the switch probes subsequent slots within the same call. Index wraparound uses conditional comparison (`idx + 1 == NumOutputs ? 0 : idx + 1` / `if (++idx == NumOutputs) idx = 0`) instead of integer division (`%`), avoiding divider latency on arbitrary `NumOutputs`.
- **Cache-Line Isolation:** Both `round_robin_switch` and `next_` are `alignas(64)` to prevent false-sharing RFO traffic on the mutable cursor.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/bridge/round_robin_switch.hpp`](../../../include/slabflux/bridge/round_robin_switch.hpp)
- **Primary Template:** `slabflux::bridge::round_robin_switch<T, NumOutputs>` (`alignas(64)`)
  - **Internal State:** Fixed array `slot outputs_[NumOutputs]{}` (each `slot` holds `void* conduit_ptr` and `bool (*push_fn)(void*, T*)`) and `alignas(64) std::size_t next_{0}`.
  - **`bind_track(std::size_t index, Conduit& conduit) noexcept`:** Binds an output conduit at `index < NumOutputs` via a stateless function pointer invoking `static_cast<Conduit*>(c)->try_push(item)`.
  - **`SLAB_HOT bool route(T* raw_ptr) noexcept`:** Returns `false` if `raw_ptr == nullptr`. Scans up to `NumOutputs` slots starting from `next_` under `SLAB_FLAT_PATH`; on the first successful `push_fn`, advances `next_` and returns `true`. Returns `false` if all bound outputs are saturated.

## 3. References

1. Cardellini, Emiliano, et al. "The State of the Art in Locally Distributed Web-server Systems", *ACM Computing Surveys*, 2002.
