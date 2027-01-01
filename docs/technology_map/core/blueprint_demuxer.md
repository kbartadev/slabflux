# Blueprint: Compile-Time Tag Demuxing & Vectorized Routing

**Header:** [`include/slabflux/core/demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp)

## 1. Architectural Role
Decouples untyped transport tokens (`tagged_pointer` from [`memory.hpp`](../../../include/slabflux/core/memory.hpp)) from strongly-typed `pipeline` dispatch without RTTI or `dynamic_cast`, using C++20 concepts and fold expressions for O(1) branchless routing and 4-wide AVX2 SIMD unrolling.

## 2. Core Components & API Quick-Reference

- **`tagged_pointer` ([`memory.hpp`](../../../include/slabflux/core/memory.hpp))**:
  - 8-byte wrapper (`uint64_t data{0}`) packing a 16-bit tag in bits `[63:48]` and a 48-bit canonical pointer in bits `[47:0]`.
  - `tagged_pointer::pack(uint16_t tag, void* ptr)`
  - `tag()` -> `uint16_t` (`data >> 48`)
  - `ptr()` / `get_address()` -> `void*` (sign-extends bit 47 via `static_cast<int64_t>(data << 16) >> 16` to preserve canonical kernel/mmap addresses).
- **`DemuxableEvent` concept ([`demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp))**:
  - Requires `{ T::ID } -> std::convertible_to<uint16_t>`.
- **`template <DemuxableEvent... SupportedEvents> struct demuxer`**:
  - `template <typename PipelineType> static SLAB_FORCE_INLINE void route(tagged_pointer tp, PipelineType& pipe) noexcept`:
    - `static_assert`s that `pipe.dispatch(e)` is valid for every `SupportedEvents&`.
    - Evaluates a non-short-circuiting comma fold expression over `SupportedEvents...` checking `current_tag == SupportedEvents::ID` and calling `pipe.dispatch(*reinterpret_cast<SupportedEvents*>(payload))`.
    - In non-`NDEBUG` builds, logs unknown tags to `std::cerr`.
  - `template <typename PipelineType> struct instance`:
    - `explicit instance(PipelineType& p)`
    - `SLAB_FORCE_INLINE void dispatch(tagged_pointer tp) noexcept` — Calls `demuxer<SupportedEvents...>::route(tp, pipe)`.
    - `SLAB_FORCE_INLINE void dispatch_simd(__m256i vec) noexcept` — Stores 4 `tagged_pointer`s to an `alignas(32)` stack array via `_mm256_store_si256` and dispatches them in a `#pragma GCC unroll 4` loop.

## 3. Integration & Constraints
- **Canonical Address Preservation**: `tagged_pointer::ptr()` uses arithmetic right-shift (`<< 16 >> 16`) rather than simple masking so negative/high-half canonical addresses remain valid.
- **Compile-Time Contract**: All `SupportedEvents` must expose a `static constexpr` (or `uint16_t`-convertible) `ID` and have a matching `dispatch(Event&)` overload on `PipelineType`.
- **Headers**:
  - [`include/slabflux/core/demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp)
  - [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
