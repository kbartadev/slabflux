# SlabFlux Automation: Tensor Node (`slabflux/automation/tensor_node.hpp`)

## 1. Architectural Overview
`tensor_node<KernelMathPolicy, FixedMatrixDimension, InputEvent>` (constrained by `requires Tensor<InputEvent>`) wraps a fixed-size `compute::matrix<float, FixedMatrixDimension>` and `compute::engine<KernelMathPolicy>` so automation workloads plug directly into `core::pipeline` via the `on` handler contract.

## 2. Entry Points
- **`on_vector_batch(const E** events, size_t count)`**: Hot-path burst loop invoking `pulse(*events[i])` to keep instructions resident in I-Cache.
- **`on(core::managed_data<InputEvent, Pool>& managed_ev)`**: Executes `pulse(*managed_ev)` and releases the envelope back to its pool.
- **`on(const E& ev)`**: Single-event pipeline entry forwarding directly to `pulse(ev)`.
