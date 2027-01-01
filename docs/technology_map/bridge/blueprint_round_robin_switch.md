# Blueprint: round_robin_switch.hpp

**Header:** [`include/slabflux/bridge/round_robin_switch.hpp`](../../../include/slabflux/bridge/round_robin_switch.hpp)

## 1. Architectural Role
`round_robin_switch` implements deterministic, lock-free Fan-Out routing that distributes `T*` payloads across `NumOutputs` downstream conduits without dereferencing the payloads or blocking on saturated targets.

## 2. Core Components & API Quick-Reference

### `slabflux::bridge::round_robin_switch<T, NumOutputs>` (`round_robin_switch.hpp`)
- **Layout**: `alignas(64)` class containing `slot outputs_[NumOutputs]{}` (each storing `void* conduit_ptr` and `bool (*push_fn)(void*, T*)`) and an isolated `alignas(64) std::size_t next_{0}` cursor.
- **Methods**:
  - `template <typename Conduit> void bind_track(std::size_t index, Conduit& conduit) noexcept` — Binds `conduit` at `index` (if `index < NumOutputs`) using a type-erased wrapper calling `static_cast<Conduit*>(c)->try_push(item)`.
  - `SLAB_HOT bool route(T* raw_ptr) noexcept` — Returns `false` immediately if `!raw_ptr`. Otherwise scans up to `NumOutputs` slots starting from `next_` (`SLAB_FLAT_PATH`), advancing `idx` via conditional wrap (`if (++idx == NumOutputs) idx = 0`). On the first successful `try_push`, updates `next_ = (idx + 1 == NumOutputs) ? 0 : idx + 1` and returns `true`; returns `false` if all bound targets are full or unbound.

## 3. Integration & Constraints
- **Conduit Contract**: Bound `Conduit` types must provide `bool try_push(T*)` and outlive the switch.
- **Zero-Copy & Non-Blocking**: `route()` never dereferences `raw_ptr` and skips saturated or unbound slots without blocking.
- **Header**: [`include/slabflux/bridge/round_robin_switch.hpp`](../../../include/slabflux/bridge/round_robin_switch.hpp)
- **Related Docs**: [bridge.index.md](bridge.index.md)
