# Foundation: demuxer.hpp

**Header:** [`include/slabflux/core/demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp)

## 1. Theoretical & Hardware Foundation

`demuxer.hpp` implements O(1) static event demultiplexing from tagged pointers without virtual dispatch or RTTI:

- **Tagged-Pointer Tag Resolution**: Each event token (`tagged_pointer`) packs a 16-bit event identifier (`tp.tag()`) alongside the payload address (`tp.ptr()`), allowing type-safe dispatch without dereferencing a type header or vtable.
- **Branchless Fold-Expression Dispatch**: `demuxer::route()` evaluates a non-short-circuiting C++20 comma fold expression over ternary expressions (`current_tag == SupportedEvents::ID ? ... : void()`). Avoiding short-circuiting `||` chains encourages the compiler to emit predicated `CMOV` instructions or jump tables, reducing branch-misprediction pipeline flushes.
- **SIMD Batch Unpacking**: `demuxer::instance::dispatch_simd(__m256i vec)` accepts four packed 64-bit `tagged_pointer`s in a 256-bit AVX2 register, stores them to a 32-byte-aligned stack buffer via `_mm256_store_si256`, and dispatches them in a `#pragma GCC unroll 4` loop.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/core/demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp)
- **Dependencies:** `slabflux/core/memory.hpp`
- **Verified Symbols:**
  - `slabflux::core::DemuxableEvent<T>` (`concept`): requires `{ T::ID } -> std::convertible_to<uint16_t>`.
  - `slabflux::core::demuxer<DemuxableEvent... SupportedEvents>`:
    - `route<PipelineType>(tagged_pointer tp, PipelineType& pipe) noexcept`: `static_assert`s that `pipe.dispatch(SupportedEvents&)` exists for all `SupportedEvents`, then routes `tp` by `tp.tag()`.
    - `instance<PipelineType>`: holds `PipelineType& pipe` and exposes `dispatch(tagged_pointer)` and `dispatch_simd(__m256i)`.

## 3. References

1. Fog, Agner. "Optimizing software in C++", Technical University of Denmark, 2023.
2. Intel Corporation. "Intel® 64 and IA-32 Architectures Optimization Reference Manual" (Branch Prediction).
