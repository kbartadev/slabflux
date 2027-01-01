# Blueprint: Core Routing & Gateways Architecture

## 1. Architectural Role
Provides lock-free fan-out/fan-in traffic distribution, compile-time type demultiplexing, LSN sequence reordering, pool-backed event gateways, socket egress, and atomic logic hotpatching without locks or dynamic dispatch on the hot path.

## 2. Core Components & API Quick-Reference
- **Fan-Out (`round_robin_switch<T, NumOutputs>`)** — [`round_robin_switch.hpp`](../../../include/slabflux/bridge/round_robin_switch.hpp) (`namespace slabflux::bridge`, `alignas(64)`):
  - `bind_track(std::size_t index, Conduit& conduit) noexcept` — Registers an output conduit (`try_push(T*)`).
  - `SLAB_HOT bool route(T* raw_ptr) noexcept` — Rotates from `next_` across `NumOutputs` using conditional wraparound; returns `false` if `raw_ptr == nullptr` or all conduits are full.
- **Fan-In (`round_robin_poller<T, NumInputs>`)** — [`round_robin_poller.hpp`](../../../include/slabflux/bridge/round_robin_poller.hpp) (`namespace slabflux::bridge`, `alignas(64)`):
  - `bind_track(std::size_t index, Conduit& conduit) noexcept` — Registers an input conduit (`try_pop(T*&)`).
  - `SLAB_HOT T* poll() noexcept` — Polls bound conduits in fair-share rotation from `next_`; returns `nullptr` if all are empty.
- **Type Demultiplexing (`demuxer<SupportedEvents...>`)** — [`demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp) (`namespace slabflux::core`):
  - `DemuxableEvent<T>` concept requires `T::ID` convertible to `uint16_t`.
  - `route(tagged_pointer tp, PipelineType& pipe) noexcept` — Matches `tp.tag()` against `SupportedEvents::ID` via C++20 fold expressions and invokes `pipe.dispatch(*reinterpret_cast<SupportedEvents*>(tp.ptr()))`.
  - Nested `instance<PipelineType>` provides `dispatch(tagged_pointer)` and `dispatch_simd(__m256i vec)` (unrolled 4-way dispatch).
- **Sequence Reconstruction (`hole_puncher<T, WindowSize>`)** — [`hole_puncher.hpp`](../../../include/slabflux/core/hole_puncher.hpp) (`namespace slabflux::core`):
  - `WindowSize` must be a power of 2.
  - `insert(uint64_t lsn, const T& data)`, `mark_skipped(uint64_t lsn)`, `has_ready()`, `reset(uint64_t next_expected_lsn = 0)`, `flush_ready(Func&& processor)` (emits contiguous ready prefix and invokes `decay_reorder_window()`), and `jitter_recovery_policy()` (skips oldest 5% when `peak_jitter_ > WindowSize * 9 / 10`).
- **Pool-Backed Event Gateway (`event_gateway<Pool, Conduit = void>`)** — [`event_gateway.hpp`](../../../include/slabflux/core/event_gateway.hpp) (`namespace slabflux::core`):
  - `drain<EventType, BatchSize = 16>(F&& func)` — Pops a batch from the bound conduit, invokes `func(event_ref<EventType>)`, and calls `pool_.release_batch(batch, count)`.
  - `consume(EventType* ev, F&& func)` / `consume(F&& func)` — Single-event execution followed by `pool_.release(ev)`.
  - `publish<EventType>(Args&&... args)` — Allocates via `pool_.make(...)` and pushes to `bus_ptr_`.
- **Standard Socket Egress (`standard_egress_gateway<TargetConduit, PoolType, MaxBurstSize = 32>`)** — [`network_conduit.hpp`](../../../include/slabflux/core/network_conduit.hpp) (`namespace slabflux::core`, `alignas(64)`):
  - `poll_egress() noexcept` — Drains up to `MaxBurstSize` frames via `pop_batch`, transmits via `::send(socket_fd_, ..., MSG_NOSIGNAL)`, releases to `mem_pool_` on success, and calls `revert_batch` on `EAGAIN`/`EWOULDBLOCK`.
  - `attach_fault_reporter(void* arbiter, void (*fn)(void*, uint32_t)) noexcept`.
- **Hotpatching (`hotpatch_bridge<LogicT>`)** — [`hotpatch_bridge.hpp`](../../../include/slabflux/bridge/hotpatch_bridge.hpp) (`namespace slabflux::bridge`):
  - `update_logic(LogicT* new_logic) noexcept` — Atomic store with `std::memory_order_release`.
  - `execute_current(const E& e) noexcept` — Atomic load with `std::memory_order_acquire`, invoking `->process(e)`.

## 3. Integration & Constraints
- **Cache-Line Alignment**: `round_robin_switch`, `round_robin_poller`, and `standard_egress_gateway` are `alignas(64)` with isolated cursors/counters to prevent RFO stalls and false sharing.
- **Compile-Time Validation**: `demuxer::route` statically asserts that `PipelineType` implements `dispatch(T&)` for every registered event; `hole_puncher` statically asserts power-of-2 `WindowSize`.
- **Headers**:
  - [`include/slabflux/bridge/round_robin_switch.hpp`](../../../include/slabflux/bridge/round_robin_switch.hpp)
  - [`include/slabflux/bridge/round_robin_poller.hpp`](../../../include/slabflux/bridge/round_robin_poller.hpp)
  - [`include/slabflux/core/demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp)
  - [`include/slabflux/core/hole_puncher.hpp`](../../../include/slabflux/core/hole_puncher.hpp)
  - [`include/slabflux/core/event_gateway.hpp`](../../../include/slabflux/core/event_gateway.hpp)
  - [`include/slabflux/core/network_conduit.hpp`](../../../include/slabflux/core/network_conduit.hpp)
  - [`include/slabflux/bridge/hotpatch_bridge.hpp`](../../../include/slabflux/bridge/hotpatch_bridge.hpp)
