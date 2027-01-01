# Blueprint: tagged_pointer & Static Demuxer

**Headers:** [`include/slabflux/core/demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp), [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)

## 1. Architectural Role
`tagged_pointer` and `demuxer` form the zero-overhead polymorphic event dispatch layer. `tagged_pointer` packs a 16-bit event type identifier into the upper 16 bits of an 8-byte pointer, allowing `demuxer` to route events to strongly typed pipeline handlers in O(1) without virtual tables or heap-allocated message envelopes.

## 2. Core Components & API Quick-Reference
- **`struct tagged_pointer`** (`slabflux::core`, in [`memory.hpp`](../../../include/slabflux/core/memory.hpp))
  - `uint64_t data{0}`
  - `TAG_MASK = 0xFFFF000000000000`, `PTR_MASK = 0x0000FFFFFFFFFFFF`.
  - `static tagged_pointer pack(uint16_t tag, void* ptr) noexcept` — Encodes `tag` in bits 48..63 and `ptr` in bits 0..47.
  - `uint16_t tag() const noexcept` — Extracts the 16-bit tag (`data >> 48`).
  - `void* ptr() const noexcept` / `void* get_address() const noexcept` — Restores canonical x86-64 address via sign-extension (`static_cast<int64_t>(data << 16) >> 16`).
- **`template <typename T> concept DemuxableEvent`** (`slabflux::core`, in [`demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp))
  - Requires `{ T::ID } -> std::convertible_to<uint16_t>;`.
- **`template <DemuxableEvent... SupportedEvents> struct demuxer`** (`slabflux::core`, in [`demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp))
  - `template <typename PipelineType> static void route(tagged_pointer tp, PipelineType& pipe) noexcept` (`SLAB_FORCE_INLINE`)
    - Compile-time `static_assert` verifies `pipe.dispatch(SupportedEvents&)` exists for every event in `SupportedEvents...`.
    - Uses a non-short-circuiting C++20 fold expression over `SupportedEvents` to match `tp.tag() == SupportedEvents::ID` and call `pipe.dispatch(*reinterpret_cast<SupportedEvents*>(payload))`.
    - In debug builds (`#ifndef NDEBUG`), logs unknown tags to `std::cerr`.
  - **`template <typename PipelineType> struct instance`**:
    - Holds `PipelineType& pipe`.
    - `void dispatch(tagged_pointer tp) noexcept` (`SLAB_FORCE_INLINE`) — Calls `demuxer<SupportedEvents...>::route(tp, pipe)`.
    - `void dispatch_simd(__m256i vec) noexcept` (`SLAB_FORCE_INLINE`) — Stores a 256-bit AVX register into 4 aligned `tagged_pointer`s and dispatches all 4 with `#pragma GCC unroll 4`.

## 3. Integration & Constraints
- **Address Space**: Assumes 48-bit virtual addresses on x86-64 with canonical sign-extension in bits 48..63.
- **Event Contract**: Every event type passed to `demuxer` must define `static constexpr uint16_t ID` (or convertible to `uint16_t`), and the target `PipelineType` must implement `dispatch(EventType&)` for all registered events.
- **Headers**: [`include/slabflux/core/demuxer.hpp`](../../../include/slabflux/core/demuxer.hpp), [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp).
