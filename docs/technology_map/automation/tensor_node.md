# SlabFlux Automation: Tensor Node ([`slabflux/automation/tensor_node.hpp`](../../../include/slabflux/automation/tensor_node.hpp))

## 1. Architectural Overview
Namespace: `slabflux::automation`

`tensor_node<KernelMathPolicy, FixedMatrixDimension, InputEvent>` (constrained by `requires Tensor<InputEvent>`) is a non-intrusive automation wrapper that binds a fixed-dimension SIMD state matrix (`slabflux::compute::matrix<float, FixedMatrixDimension>`) and an AVX-accelerated compute engine (`slabflux::compute::engine<KernelMathPolicy>`) to `core::pipeline`. Wiring tensor math kernels directly into a lock-free event pipeline often forces dynamic heap allocation for intermediate state matrices, `std::function` dispatch per event, or manual pool-release boilerplate inside user math code—where forgetting to return `managed_data` envelopes to the slab pool leaks bounded memory and per-event virtual dispatch breaks instruction-cache locality across bursts.

`tensor_node` eliminates both hazards by exposing `event_types` for `core::demuxer` static topology discovery and `on` / `on_vector_batch` handlers for `core::pipeline` dispatch. On each incoming `Tensor` event or batch, it executes `pulse()`, automatically releases `core::managed_data` envelopes back to their pool, and exposes the resulting state zero-copy via `view_state()`.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename KernelMathPolicy, size_t FixedMatrixDimension, typename InputEvent> requires Tensor<InputEvent> class tensor_node`
- **Template Parameters:**
  - `KernelMathPolicy`: Mathematical kernel policy passed to `slabflux::compute::engine`.
  - `FixedMatrixDimension`: Compile-time element count of the internal `float` SIMD state block.
  - `InputEvent`: Triggering event type; must satisfy the `Tensor` concept (`slabflux/automation/tensor_binding.hpp`).
- **Private Members:**
  - `slabflux::compute::matrix<float, FixedMatrixDimension> internal_matrix`: Fixed-dimension `float` state matrix.
  - `slabflux::compute::engine<KernelMathPolicy> physical_engine`: Stateless/policy-driven SIMD execution engine.
- **Type Aliases:**
  - `using event_types = std::tuple<InputEvent>;` — static topology discovery tuple consumed by `core::demuxer`.

## 3. Algorithms, Concurrency & Invariants
- **Hot-Path Execution (`SLAB_HOT` / `SLAB_FORCE_INLINE`):**
  - `on_vector_batch(const E** events, size_t count)` iterates linearly over `count` event pointers and invokes `pulse(*events[i])` to maximize I-Cache residency across a burst.
  - `on(core::managed_data<InputEvent, Pool>& managed_ev)` executes `pulse(*managed_ev)` and immediately returns the event envelope to its pool via `managed_ev.release()`.
  - `on(const E& ev)` forwards a single event directly to `pulse(ev)`.
- **Kernel Pulse (`pulse(const InputContext& ctx)`):**
  - Casts `ctx.data()` to `const float*` and calls `physical_engine.execute_pulse(internal_matrix, raw_ptr, ctx.numel())`.
  - Callers must ensure the underlying tensor data is `float`-compatible; no runtime `dtype()` check is performed in `pulse()`.
- **Concurrency:** `tensor_node` performs no internal locking and assumes single-writer / pipeline-lane ownership of `internal_matrix`.

## 4. Public API & Signatures
```cpp
namespace slabflux::automation {

template <typename KernelMathPolicy, size_t FixedMatrixDimension, typename InputEvent>
requires Tensor<InputEvent>
class tensor_node {
public:
    using event_types = std::tuple<InputEvent>;

    tensor_node() = default;

    template <typename E>
    requires std::is_same_v<E, InputEvent>
    SLAB_HOT void on_vector_batch(const E** events, size_t count) noexcept;

    template <typename Pool>
    SLAB_HOT void on(core::managed_data<InputEvent, Pool>& managed_ev) noexcept;

    template <typename E>
    requires std::is_same_v<E, InputEvent>
    SLAB_HOT void on(const E& ev) noexcept;

    template <Tensor InputContext>
    SLAB_FORCE_INLINE void pulse(const InputContext& ctx) noexcept;

    [[nodiscard]] SLAB_FORCE_INLINE std::span<const float, FixedMatrixDimension> view_state() const noexcept;

    [[nodiscard]] SLAB_FORCE_INLINE const float* peek_raw_buffer() const noexcept; // deprecated
};

} // namespace slabflux::automation
```
- `view_state() const noexcept`: Returns a bounds-typed `std::span<const float, FixedMatrixDimension>` over `internal_matrix.storage` (zero-copy).
- `peek_raw_buffer() const noexcept`: Deprecated; returns raw `internal_matrix.storage` pointer for external telemetry.

## 5. Internal Dependencies
- [`slabflux/compute/engine.hpp`](../../../include/slabflux/compute/engine.hpp)
- [`slabflux/meta.hpp`](../../../include/slabflux/meta.hpp)
- [`slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
- [`slabflux/automation/tensor_binding.hpp`](../../../include/slabflux/automation/tensor_binding.hpp)
