# Foundation: non_temporal_writer.hpp

**Header:** [`include/slabflux/core/non_temporal_writer.hpp`](../../../include/slabflux/core/non_temporal_writer.hpp)

## 1. Theoretical & Hardware Foundation

- **Cache-Bypassing Non-Temporal Stores:** Standard store instructions allocate a cache line in L1/L2/L3 (write-allocate / RFO) before modifying it. For write-only streaming traffic (such as IPC ring payloads or egress frames), read-for-ownership pollutes the CPU cache hierarchy and evicts hot working-set lines. Non-temporal streaming stores (`_mm512_stream_si512` and `_mm256_stream_si256`) bypass the cache hierarchy and route writes through the processor's Write-Combining (WC) buffers directly toward memory.
- **Alignment & Ordering Constraints:** x86-64 non-temporal vector stores require the destination pointer to be aligned to the vector width (64 bytes for 512-bit AVX-512 stores, 32 bytes for 256-bit AVX stores). Unaligned addresses fault on hardware, so the writer enforces alignment before issuing the store. Because non-temporal stores are weakly ordered with respect to normal stores, an `_mm_sfence()` instruction is issued to drain the WC buffers and establish global visibility.
- **Compile-Time Width Dispatch:** Using C++20 concepts (`StreamableVector`) and template specialization (`vector_stream_traits<Width>`), vector width selection is resolved at compile time with zero runtime branching.

## 2. Grounding in Codebase

- **Verified Header:** [`include/slabflux/core/non_temporal_writer.hpp`](../../../include/slabflux/core/non_temporal_writer.hpp) (namespace `slabflux::core`)
- **Verified Symbols & Invariants:**
  - `template <std::size_t Width> struct vector_stream_traits`:
    - `vector_stream_traits<64>` (under `#if defined(__AVX512F__)`): `stream(void* dst, V vec)` emits `_mm512_stream_si512`.
    - `vector_stream_traits<32>`: `stream(void* dst, V vec)` emits `_mm256_stream_si256`.
  - `template <typename V> concept StreamableVector`: constrains `sizeof(V)` to `32` or `64` bytes.
  - `class non_temporal_writer`:
    - `stream_write(void* dst, VecT vec)` (`StreamableVector`): validates `(reinterpret_cast<uintptr_t>(dst) & (sizeof(VecT) - 1)) == 0`, invoking `SLAB_HARDWARE_HALT()` on misalignment; dispatches to `vector_stream_traits<sizeof(VecT)>::stream(dst, vec)` and finishes with `_mm_sfence()`.
    - `stream_write(void* dst, const void* src)`: loads an aligned block via `_mm512_load_si512` (when `__AVX512F__` is defined) or `_mm256_load_si256` (when `__AVX2__` is defined) and forwards to `stream_write(dst, data)`, falling back to `std::memcpy(dst, src, 32)` + `_mm_sfence()` otherwise.

## 3. References

1. **Intel Corporation**. *Intel 64 and IA-32 Architectures Software Developer's Manual*. (Non-temporal streaming via `_mm512_stream_si512`, `_mm256_stream_si256`, and Write-Combining buffer semantics with `SFENCE`).
