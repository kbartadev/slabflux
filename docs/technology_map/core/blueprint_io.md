# Blueprint: Core I/O & Hardware Streaming

## 1. Architectural Role
The Core I/O headers in `slabflux::core` provide cache-bypassing non-temporal writes, store/line-fill buffer serialization, cache-line write-back persistence, and zero-syscall endian translation. Together they minimize L1–L3 cache pollution during journaling/egress and enforce hardware memory ordering for DMA and persistent media.

## 2. Core Components & API Quick-Reference

### Non-Temporal Streaming ([`non_temporal_writer.hpp`](../../../include/slabflux/core/non_temporal_writer.hpp))
- **`StreamableVector<V>`**: Concept requiring `sizeof(V) == 32 || sizeof(V) == 64`.
- **`vector_stream_traits<Width>`**: Dispatches `_mm512_stream_si512` (`Width == 64`, under `__AVX512F__`) and `_mm256_stream_si256` (`Width == 32`).
- **`class non_temporal_writer`**:
  - `template <StreamableVector VecT> static SLAB_FORCE_INLINE void stream_write(void* dst, VecT vec) noexcept` — Verifies `(uintptr_t(dst) & (sizeof(VecT) - 1)) == 0` (calls `SLAB_HARDWARE_HALT()` if misaligned), emits the non-temporal store, and issues `_mm_sfence()`.
  - `static SLAB_FORCE_INLINE void stream_write(void* dst, const void* src) noexcept` — Loads 64 B (`__AVX512F__`) or 32 B (`__AVX2__`) and calls `stream_write(dst, vec)` (falls back to `std::memcpy(dst, src, 32)` + `_mm_sfence()` otherwise).

### Buffer Flushing ([`buffer_flush.hpp`](../../../include/slabflux/core/buffer_flush.hpp))
- **`static inline void force_lfb_drain() noexcept`** — Executes `_mm_sfence()` followed by `asm volatile ("lock; addq $0, %0" : "+m" (dummy) : : "memory")` on a stack variable to serialize memory operations and drain write-combining/fill buffers.

### Persistent Cache Flush ([`eternal_memory.hpp`](../../../include/slabflux/core/eternal_memory.hpp))
- **`inline void persist_block(const void* addr, size_t len) noexcept`** — Iterates `[addr, addr + len)` in 64-byte cache-line increments, issuing `_mm_clwb` on each line followed by a trailing `_mm_sfence()`.

### Endian Translation ([`endian.hpp`](../../../include/slabflux/core/endian.hpp))
- **`template <typename T> SLAB_FORCE_INLINE static constexpr T byteswap_constexpr(T value) noexcept`** — Compile-time byte swap for 1, 2, 4, and 8-byte integral types (excluding `bool`).
- **`class endian`**:
  - `network_to_host16/32/64` and `host_to_network16/32/64` — `constexpr` swaps when `std::endian::native == std::endian::little`.
  - `static void translate_header_128(void* header_ptr) noexcept` — Under `__AVX2__`, performs two 64-bit byte-swaps across a 16-byte header in one `_mm_shuffle_epi8` instruction (mask `7..0, 15..8`); falls back to two `network_to_host64` calls otherwise.

## 3. Integration & Constraints
- **Alignment**: `non_temporal_writer::stream_write` requires `dst` to be 32-byte or 64-byte aligned matching `VecT`; unaligned pointers trigger `SLAB_HARDWARE_HALT()`.
- **Related headers & docs**:
  - [`include/slabflux/core/non_temporal_writer.hpp`](../../../include/slabflux/core/non_temporal_writer.hpp)
  - [`include/slabflux/core/buffer_flush.hpp`](../../../include/slabflux/core/buffer_flush.hpp)
  - [`include/slabflux/core/eternal_memory.hpp`](../../../include/slabflux/core/eternal_memory.hpp)
  - [`include/slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp)
  - [blueprint_eternal_memory.md](blueprint_eternal_memory.md)
