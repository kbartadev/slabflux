# Foundation: Hotpatching & Quiescent States

**Header:** [`include/slabflux/bridge/hotpatch_bridge.hpp`](../../../include/slabflux/bridge/hotpatch_bridge.hpp)

## 1. Theoretical & Hardware Foundation
`hotpatch_bridge` enables lock-free runtime replacement of a logic handler pointer on the hot path using C++11 release-acquire atomic semantics:

- **Atomic Release-Acquire Pointer Swap**: `update_logic(LogicT* new_logic)` publishes the replacement handler via `active_logic_.store(new_logic, std::memory_order_release)`. Hot-path callers invoke `execute_current(const E& e)`, which loads the pointer via `active_logic_.load(std::memory_order_acquire)` and dispatches `->process(e)`.
- **External Quiescent-State Lifetime Requirement**: The release-acquire pair guarantees memory visibility of the newly constructed `LogicT` instance to subsequent readers, without mutexes or dynamic allocation. Note that `hotpatch_bridge` itself does not track reader epochs or grace periods; the caller is responsible for ensuring any retired `LogicT*` remains valid until all concurrent `execute_current` invocations have reached a quiescent state.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/bridge/hotpatch_bridge.hpp`](../../../include/slabflux/bridge/hotpatch_bridge.hpp)
- **Verified Symbols & Invariants**:
  - `slabflux::bridge::hotpatch_bridge<LogicT>`:
    - `std::atomic<LogicT*> active_logic_{nullptr}`
    - `void update_logic(LogicT* new_logic) noexcept` — stores `new_logic` with `std::memory_order_release`.
    - `template<typename E> inline void execute_current(const E& e) noexcept` — loads `active_logic_` with `std::memory_order_acquire` and calls `->process(e)`.

## 3. References
1. **McKenney, Paul E.** (1998). *Read-Copy Update: Using Execution History to Solve Concurrency Problems*. Parallel and Distributed Computing and Systems.
2. **Hicks, Michael, and Nettles, Scott**. (2005). *Dynamic Software Updating*. ACM Transactions on Programming Languages and Systems.
