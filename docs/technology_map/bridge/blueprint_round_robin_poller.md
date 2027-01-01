# Blueprint: round_robin_poller.hpp

**Header:** [`include/slabflux/bridge/round_robin_poller.hpp`](../../../include/slabflux/bridge/round_robin_poller.hpp)

## 1. Architectural Role
`round_robin_poller` implements fair-share, lock-free Fan-In multiplexing across `NumInputs` upstream conduits into a single consumer stream, preventing high-throughput sources from starving lower-frequency sources.

## 2. Core Components & API Quick-Reference

### `slabflux::bridge::round_robin_poller<T, NumInputs>` (`round_robin_poller.hpp`)
- **Layout**: `alignas(64)` class containing `slot inputs_[NumInputs]{}` (each storing `void* conduit_ptr` and `bool (*pop_fn)(void*, T*&)`) and an isolated `alignas(64) std::size_t next_{0}` cursor.
- **Methods**:
  - `round_robin_poller() = default;`
  - `template <typename Conduit> void bind_track(std::size_t index, Conduit& conduit) noexcept` — Binds `conduit` at `index` (if `index < NumInputs`) using a type-erased wrapper calling `static_cast<Conduit*>(c)->try_pop(out)`.
  - `[[nodiscard]] SLAB_HOT T* poll() noexcept` — Scans up to `NumInputs` slots starting from `next_` (`SLAB_FLAT_PATH`). On the first successful `try_pop`, advances `next_ = (idx + 1 == NumInputs) ? 0 : idx + 1` and returns `raw_ptr`; returns `nullptr` if all bound conduits are empty.

## 3. Integration & Constraints
- **Conduit Contract**: Bound `Conduit` types must provide `bool try_pop(T*&)` and outlive the poller.
- **Single-Item Per Poll**: `poll()` returns at most one `T*` per invocation and transfers the raw pointer without dereferencing or managing ownership.
- **Unbound Slots**: Slots with `pop_fn == nullptr` are safely skipped during rotation.
- **Header**: [`include/slabflux/bridge/round_robin_poller.hpp`](../../../include/slabflux/bridge/round_robin_poller.hpp)
- **Related Docs**: [bridge.index.md](bridge.index.md)
