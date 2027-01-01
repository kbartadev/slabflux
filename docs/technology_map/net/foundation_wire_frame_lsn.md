# Foundation: wire_frame_lsn.hpp

**Header:** [`include/slabflux/net/wire_frame_lsn.hpp`](../../../include/slabflux/net/wire_frame_lsn.hpp)

## 1. Theoretical & Hardware Foundation
- **Zero-Copy Binary Wire Parity:** Enforcing `std::is_trivially_copyable_v<Payload>` and `std::is_standard_layout_v<Payload>` guarantees that the in-memory representation of `wire_frame_lsn<Payload>` can be mapped directly into shared memory (SHM) pools and asynchronous I/O rings (`io_uring`) without marshalling or heap indirection.
- **Cache-Line Alignment & Fixed 32-Byte Header:** Aligning the structure to `slabflux::core::CACHE_LINE_SIZE` prevents false sharing across cores and aligns DMA boundaries. The first 32 bytes (`lsn`, `ingress_ts`, `cluster_id`, `client_id`, `length`, `type_id`, `reserved_pad`) are explicitly padded to a 32-byte boundary, followed by an inline `union { Payload payload; uint64_t control; }` and a trailing `checksum`.
- **Hardware-Accelerated Header Integrity (SSE4.2 CRC32C):** `validate_header_integrity()` hashes the four 64-bit words of the 32-byte header using the x86 SSE4.2 `_mm_crc32_u64` intrinsic, executing in fixed register-to-register instructions without table lookups.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/net/wire_frame_lsn.hpp`](../../../include/slabflux/net/wire_frame_lsn.hpp)
- **Verified Symbols & Invariants:**
  - `template <typename Payload> struct alignas(slabflux::core::CACHE_LINE_SIZE) slabflux::net::wire_frame_lsn`:
    - Compile-time checks: `std::is_trivially_copyable_v<Payload>` and `std::is_standard_layout_v<Payload>`.
    - 32-byte header fields: `uint64_t lsn`, `uint64_t ingress_ts`, `uint32_t cluster_id`, `uint32_t client_id`, `uint32_t length`, `uint16_t type_id`, `uint16_t reserved_pad`.
    - Body & trailer: `union { Payload payload; uint64_t control; }` and `uint64_t checksum`.
    - `static constexpr size_t total_size()` returning `sizeof(wire_frame_lsn<Payload>)`.
    - `validate_header_integrity() const noexcept`: Computes CRC32C over `header_ptr[0..3]` via `_mm_crc32_u64` and returns `crc != 0`.

## 3. References
1. **Lamport, L.** (1978). *Time, Clocks, and the Ordering of Events in a Distributed System*. Communications of the ACM.
2. **Ousterhout, J. K.** (1990). *Why aren't operating systems getting faster as fast as hardware?* USENIX. (Impact of payload serialization and marshalling).
3. **Varghese, G., & Lauck, T.** (1987). *Hashed and Hierarchical Timing Wheels: Data Structures for the Efficient Implementation of a Timer Facility*.
