# Foundation: Hotpatch Bridge ([`slabflux/bridge/hotpatch_bridge.hpp`](../../../include/slabflux/bridge/hotpatch_bridge.hpp))

## 1. Theoretical & Hardware Foundation
- **Lock-Free Atomic Pointer Publication**: Replacing active business or routing logic in a running low-latency process without stopping worker threads or taking mutexes can be achieved by publishing a pointer to the new immutable/initialized logic instance via an atomic pointer with release-acquire ordering.
- **Release-Acquire Synchronization**: Storing the new pointer with `std::memory_order_release` guarantees that all initialization writes to the `LogicT` object happen-before the pointer becomes visible. Hot-path readers load the pointer with `std::memory_order_acquire`, observing a fully constructed `LogicT` instance with zero locking overhead.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/bridge/hotpatch_bridge.hpp`](../../../include/slabflux/bridge/hotpatch_bridge.hpp).
- **Verified Symbols & Invariants**:
  - `template<typename LogicT> class hotpatch_bridge` in `namespace slabflux::bridge`.
  - `std::atomic<LogicT*> active_logic_{nullptr}`: Atomic pointer to the currently active logic handler.
  - `void update_logic(LogicT* new_logic) noexcept`: Atomically swaps the active pointer using `active_logic_.store(new_logic, std::memory_order_release)`.
  - `template<typename E> inline void execute_current(const E& e) noexcept`: Loads the active pointer with `active_logic_.load(std::memory_order_acquire)` and dispatches `->process(e)`. (Callers must ensure `active_logic_` is non-null before calling `execute_current` and manage lifetime reclamation of previous `LogicT` instances externally.)

## 3. References
1. **Boehm, H.-J., & Adve, S. V.** (2008). *Foundations of the C++ Concurrency Memory Model*. PLDI. (Release-acquire pointer publication semantics).
2. **McKenney, P. E.** (2017). *Is Parallel Programming Hard, And, If So, What Can You Do About It?*. kernel.org. (Read-copy-update style pointer publication).
