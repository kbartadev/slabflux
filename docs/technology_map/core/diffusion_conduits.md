# SlabFlux Core: Diffusion Conduits ([`spatial_diffusion_conduit.hpp`](../../../include/slabflux/core/spatial_diffusion_conduit.hpp), [`ordered_diffusion_conduit.hpp`](../../../include/slabflux/core/ordered_diffusion_conduit.hpp), [`spsc_diffusion_conduit.hpp`](../../../include/slabflux/core/spsc_diffusion_conduit.hpp))

## 1. Architectural Overview
Namespace: `slabflux::core`

Traditional lock-free queues (such as `mpmc_conduit`) rely on centralized atomic `head` and `tail` sequence counters, which under high multi-core contention suffer MESI cache-line bouncing (Read-For-Ownership stalls), while scalar slot-by-slot polling wastes cycles scanning individual entries.

The **Diffusion Conduit** family replaces centralized atomic sequence tickets with a detached `uint8_t` state array scanned in parallel using AVX2/AVX-512 SIMD instructions (`_mm256_cmpeq_epi8`, `_mm256_movemask_epi8`). Three variants trade ordering guarantees against contention:
- `spatial_diffusion_conduit`: unordered MPMC scatter for high concurrent throughput.
- `ordered_diffusion_conduit`: macro-FIFO ordering with head-of-line stall bypass.
- `spsc_diffusion_conduit`: 1:1 link using local producer/consumer cursors and vectorized state updates.

## 2. SIMD Wavefront Scanning
Rather than contending on a single `fetch_add` ticket counter to claim slots:
- The conduit maintains a byte-per-slot `uint8_t` state array (`0` = Empty, `1` = Reserved, `2` = Ready, `3` = Claimed).
- A producer loads 32 state bytes into an AVX2 `__m256i` register, compares against `STATE_EMPTY` with `_mm256_cmpeq_epi8`, and extracts candidate slot indices via `_mm256_movemask_epi8` + trailing-zero count (`__builtin_ctz` / `std::countr_zero`).

## 3. Structural Variants

### `spatial_diffusion_conduit` (Unordered MPMC)
- **Hash-Offset Scatter:** Threads begin scanning from distinct hash-derived cursor offsets to spread cache-line ownership across cores and reduce RFO contention.
- **Ordering:** Does not guarantee FIFO delivery order.

### `ordered_diffusion_conduit` (Macro-FIFO with HoL Bypass)
- **Wavefront Clipping:** Uses a lazily updated shared cursor and bitmask clipping (`mask &= ~((1ULL << bit_offset) - 1)`) so threads claim slots ahead of the active wavefront.
- **Head-of-Line Bypass:** If one writer stalls while populating slot `k`, another consumer can still drain ready slot `k + 1` rather than blocking on slot `k`.

### `spsc_diffusion_conduit` (1:1 SPSC Variant)
- Eliminates shared ticket atomics; producer and consumer maintain local cursors.
- Uses AVX-512 `_mm512_storeu_si512` (when available) to publish batches of up to 64 state-byte updates per store.

## 4. SMT Backoff
When a wavefront scan finds no eligible slots (`mask == 0`), threads execute `_mm_pause()` to reduce pipeline power and avoid starving SMT sibling threads instead of spinning on atomic CAS instructions.

## 5. Public API & Symbols Reference
- `using value_type`
- `using value_type_pod`
- `get_diffused_cursor()`
- `try_push()`
- `push()`
- `try_pop()`
- `occupancy()`
- `approx_size()`

## 6. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
- [`slabflux/core/managed_data.hpp`](../../../include/slabflux/core/managed_data.hpp)
- [`slabflux/core/scoped_ptr.hpp`](../../../include/slabflux/core/scoped_ptr.hpp)
