# SlabFlux Core: Hotpatch Bridge ([`hotpatch_bridge.hpp`](../../../include/slabflux/bridge/hotpatch_bridge.hpp))

## 1. Architectural Overview
Swapping active strategy or rule-engine logic in a live low-latency process using a `std::mutex` or `std::shared_mutex` introduces lock contention and cache-line bouncing on every hot-path event, while halting the worker thread drops or delays incoming traffic. To avoid both, `slabflux::bridge::hotpatch_bridge<LogicT>` provides lock-free atomic pointer-pivoting over a single `std::atomic<LogicT*>` with release/acquire memory ordering. A control or management thread publishes a newly initialized `LogicT` instance via `update_logic`, and the hot-path worker dispatches events via `execute_current` without stopping or locking, relying on external quiescent-state or epoch-based reclamation for superseded instances.

## 2. Data Structures, Memory Layout & Alignment
- **`template<typename LogicT> class hotpatch_bridge`**:
  - `std::atomic<LogicT*> active_logic_{nullptr}`: Private atomic pointer to the currently active `LogicT` instance.

## 3. Algorithms, Concurrency & Invariants
- **Publication (`update_logic`):** Stores `new_logic` into `active_logic_` with `std::memory_order_release`, ensuring all prior initialization writes to `*new_logic` happen-before any thread that subsequently loads the pointer with acquire semantics.
- **Hot-Path Dispatch (`execute_current`):** Loads `active_logic_` with `std::memory_order_acquire` and immediately invokes `->process(e)`.
- **Preconditions & Lifetime:**
  - `execute_current` dereferences the loaded pointer unconditionally without a null check; callers must publish a valid non-null `LogicT*` via `update_logic` before calling `execute_current`.
  - Memory reclamation of superseded `LogicT` instances is not managed by `hotpatch_bridge` and must be coordinated externally (for example, via epoch-based reclamation or quiescent-state deferral).
  - `<immintrin.h>` is included in the header, though `_mm_pause` is not currently invoked in `hotpatch_bridge`.

## 4. Public API & Usage
- `template<typename LogicT> class hotpatch_bridge`:
  - `void update_logic(LogicT* new_logic) noexcept` — Atomically publishes `new_logic` using `std::memory_order_release`.
  - `template<typename E> inline void execute_current(const E& e) noexcept` — Atomically loads `active_logic_` using `std::memory_order_acquire` and calls `->process(e)`.

```cpp
slabflux::bridge::hotpatch_bridge<Strategy> bridge;
bridge.update_logic(&strategy_v1);
bridge.execute_current(event);
```

## 5. Linked Headers & Related Docs
- [`include/slabflux/bridge/hotpatch_bridge.hpp`](../../../include/slabflux/bridge/hotpatch_bridge.hpp)
