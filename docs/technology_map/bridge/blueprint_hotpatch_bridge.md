# Blueprint: Hotpatching & Dynamic Logic Swapping

**Header:** [`include/slabflux/bridge/hotpatch_bridge.hpp`](../../../include/slabflux/bridge/hotpatch_bridge.hpp)

## 1. Architectural Role
`hotpatch_bridge` provides a minimal atomic pointer-swap wrapper for hot-swapping live `LogicT` processor instances at runtime without interrupting callers of `execute_current`.

## 2. Core Components & API Quick-Reference

### `slabflux::bridge::hotpatch_bridge<LogicT>` (`hotpatch_bridge.hpp`)
- **State**:
  - `std::atomic<LogicT*> active_logic_{nullptr};`
- **Methods**:
  - `void update_logic(LogicT* new_logic) noexcept` — Atomically publishes `new_logic` via `active_logic_.store(new_logic, std::memory_order_release)`.
  - `template<typename E> inline void execute_current(const E& e) noexcept` — Loads `active_logic_.load(std::memory_order_acquire)` and invokes `->process(e)`.

## 3. Integration & Constraints
- **Initialization**: `active_logic_` starts as `nullptr`; `update_logic(non_null_ptr)` must be called before `execute_current(e)` because `execute_current` dereferences the loaded pointer without a null check.
- **Lifetime Management**: `hotpatch_bridge` does **not** track quiescent states or defer destruction of replaced `LogicT*` instances. Callers must ensure any retired `LogicT` object remains valid until all concurrent `execute_current` calls have finished using it.
- **Concept Requirement**: `LogicT` must expose `process(const E&)`.
- **Header**: [`include/slabflux/bridge/hotpatch_bridge.hpp`](../../../include/slabflux/bridge/hotpatch_bridge.hpp)
- **Related Docs**: [foundation_hotpatch_bridge.md](foundation_hotpatch_bridge.md)
