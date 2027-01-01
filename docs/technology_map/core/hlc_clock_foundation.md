# Foundation: Hybrid Logical Clock ([`slabflux/sys/hlc_clock.hpp`](../../../include/slabflux/sys/hlc_clock.hpp))

## 1. Theoretical & Hardware Foundation
- **Packed Physical-Logical Time**: Pure physical clocks can stall or produce duplicate timestamps for sub-nanosecond or concurrent events. A 64-bit Hybrid Logical Clock (HLC) packs a 48-bit physical component (nanoseconds) in the upper bits `[63:16]` and a 16-bit logical sequence in the lower bits `[15:0]`, preserving monotonic ordering when multiple events occur within the same physical tick.
- **Lock-Free Concurrent State**: Packing both components into a single `alignas(64) std::atomic<uint64_t>` allows multiple cores to advance the clock atomically using a `compare_exchange_weak` loop (`acq_rel` on success, `acquire` on failure) with `_mm_pause()` backoff to reduce interconnect contention.
- **Galois LFSR Logical Stride**: When the incoming `physical_ns` does not exceed the last recorded physical component, instead of a linear `+1` increment, the 16-bit logical field advances via a deterministic 16-bit Galois LFSR step (`(seq >> 1) ^ (-(seq & 1u) & 0xB400u)`, mapping `0` to `1`).

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/sys/hlc_clock.hpp`](../../../include/slabflux/sys/hlc_clock.hpp) (depends on `slabflux/core/hot_path_alignment.hpp`).
- **Verified Symbols & Invariants**:
  - `struct hlc_timestamp` in `namespace slabflux::sys`: `{ uint64_t physical; uint16_t logical; }` with `constexpr bool operator<(const hlc_timestamp& rhs) const noexcept`.
  - `using hlc_t = uint64_t`: Packed `[48-bit physical_ns | 16-bit logical]`.
  - `class hlc_clock`:
    - `alignas(64) std::atomic<uint64_t> state_{0}`: Single cache-line-aligned atomic state.
    - `SLAB_FORCE_INLINE hlc_t sample(uint64_t physical_ns) noexcept`: Truncates `physical_ns` to 48 bits (`& 0x0000FFFFFFFFFFFFULL`). If `p_truncated > last_phys`, sets `next = (p_truncated << 16)`; otherwise advances the 16-bit logical field via the Galois LFSR polynomial `0xB400u` and commits via `state_.compare_exchange_weak(..., std::memory_order_acq_rel, std::memory_order_acquire)` with `_mm_pause()` on contention.
    - `static SLAB_FORCE_INLINE uint64_t to_ns(hlc_t t) noexcept`: Extracts the 48-bit physical nanosecond component (`t >> 16`).

## 3. References
1. **Kulkarni, S., et al.** (2014). *Logical Physical Clocks and Consistent Snapshots in Globally Distributed Databases*. Technical Report. (HLC algorithmic proofs).
2. **Corbett, J., et al.** (2012). *Spanner: Google’s Globally-Distributed Database*. OSDI. (TrueTime and the physical limits of clock synchronization).
