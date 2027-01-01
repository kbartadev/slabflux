# SlabFlux Sys: GPU Accelerator ([`gpu_accelerator.hpp`](../../../include/slabflux/sys/gpu_accelerator.hpp))

## Background & Purpose

- **Why It Exists (The Problem):** Executing large-capacity tensor or state-vector updates synchronously on the deterministic CPU core stalls the hot-path event loop and pollutes L1/L2/L3 caches, breaking sub-microsecond latency budgets for incoming events. At the same time, coupling engine code directly to CUDA runtime calls breaks compilation on CPU-only build targets.
- **What It Is For & Where It Fits:** `gpu_accelerator` provides the asynchronous offload boundary between the CPU hot path (specifically `deterministic_ai_core`) and GPU device execution (`pointwise_update_kernel`). When built with CUDA enabled, `dispatch_pointwise_update` launches the kernel non-blockingly on a `cudaStream_t` over zero-copy pinned or unified memory; on non-CUDA builds, it compiles to a `noexcept` no-op stub. Engineers should route bulk pointwise state updates through `gpu_accelerator::dispatch_pointwise_update` when tensor capacity exceeds what should run inline on the CPU core.

## 1. Architectural Overview
Namespaces: `slabflux::sys`, `slabflux::sys::device` (when CUDA is enabled)

`gpu_accelerator` provides a unified boundary for tiering large tensor operations off the deterministic CPU mesh and onto asynchronous, heterogeneous hardware (CUDA, with architectural hooks for HIP/ROCm and Vulkan/SYCL backends).

When compiled with `__CUDACC__` or `SLABFLUX_ENABLE_CUDA`, `dispatch_pointwise_update` launches a non-blocking CUDA kernel (`pointwise_update_kernel`) on an optional `cudaStream_t`, allowing the CPU hot-path event loop to return immediately. On non-CUDA builds, `dispatch_pointwise_update` compiles to a no-op `noexcept` stub.

## 2. Data Structures, Memory Layout & Alignment
### `class alignas(64) gpu_accelerator`
- Aligned to 64 bytes (`alignas(64)`) for cache-line isolation.
- Contains no instance data members; exposes a static `SLAB_HOT` dispatch interface.

### Memory Assumptions (CUDA Path)
- `memory_state` and `weight_matrix` are passed with `__restrict__` and are expected to reside in zero-copy pinned memory (`cudaHostAlloc`) or CUDA Unified Memory accessible to the device.

## 3. Algorithms, Concurrency & Invariants
### CUDA Kernel (`slabflux::sys::device::pointwise_update_kernel`)
Enabled when `defined(__CUDACC__) || defined(SLABFLUX_ENABLE_CUDA)`:
1. Computes global thread index `idx = blockIdx.x * blockDim.x + threadIdx.x`.
2. Bounds-checks `idx < capacity`.
3. Evaluates `raw_out = (memory_state[idx] * decay_factor) + (weight_matrix[idx] * confidence)`.
4. Clamps the result to `[1e-5f, 1e6f]` via `fmaxf(1e-5f, fminf(raw_out, 1e6f))` and writes back to `memory_state[idx]`.

### Host Dispatch (`dispatch_pointwise_update`)
- **CUDA Build**: Computes `decay_factor = 1.0f - eta`, configures `THREADS_PER_BLOCK = 256` and `blocks = (capacity + THREADS_PER_BLOCK - 1) / THREADS_PER_BLOCK`, casts `stream_handle` to `cudaStream_t`, and asynchronously launches `pointwise_update_kernel<<<blocks, THREADS_PER_BLOCK, 0, stream>>>(...)`.
- **Non-CUDA Build**: Explicitly silences unused parameter warnings via `(void)` casts and returns immediately without side effects.

## 4. Public API & Signatures
```cpp
#if defined(__CUDACC__) || defined(SLABFLUX_ENABLE_CUDA)
namespace slabflux::sys::device {
    __global__ void pointwise_update_kernel(
        float* __restrict__ memory_state,
        const float* __restrict__ weight_matrix,
        float confidence,
        float decay_factor,
        size_t capacity
    );
}
#endif

namespace slabflux::sys {
    class alignas(64) gpu_accelerator {
    public:
        static SLAB_HOT void dispatch_pointwise_update(
            float* __restrict__ memory_state,
            const float* __restrict__ weight_matrix,
            float raw_token,
            float confidence,
            float eta,
            size_t capacity,
            void* stream_handle = nullptr
        ) noexcept;
    };
}
```
- `pointwise_update_kernel(...)` — CUDA device kernel performing clamped pointwise decay-and-accumulate updates over `capacity` elements.
- `dispatch_pointwise_update(...) noexcept` — Launches `pointwise_update_kernel` asynchronously on `stream_handle` when CUDA is enabled; no-op stub otherwise.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
