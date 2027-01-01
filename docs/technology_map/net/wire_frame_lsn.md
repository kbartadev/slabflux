# SlabFlux Net: Wire Frame LSN ([`slabflux/net/wire_frame_lsn.hpp`](../../../include/slabflux/net/wire_frame_lsn.hpp))

## 1. Architectural Overview
Namespace: `slabflux::net`

Standard network serialization frameworks (such as protobuf, JSON, or heap-allocated message envelopes) introduce dynamic allocation jitter, redundant memory copies, and non-deterministic parsing overhead on the hot path. Furthermore, in deterministic distributed systems, causal event ordering takes precedence over wall-clock time because wall-clock timestamps across nodes suffer from clock skew, and unaligned ring-buffer slots cause cross-core cache-line bouncing (false sharing) in SPSC and shared-memory conduits.

`wire_frame_lsn<Payload>` solves these issues with a fixed, 64-byte cache-line-aligned binary envelope that embeds a 64-bit Logical Sequence Number (LSN), hardware/kernel ingress timestamp, routing IDs, and an SSE4.2 CRC32C header checksum directly ahead of an inline trivially copyable `Payload`. Designed for zero-copy Shared Memory (SHM) pools, SPSC conduits, and kernel-bypass I/O (such as `io_uring`) without intermediate serialization, it serves as the sequence-tracking envelope for `replay_saga` and `state_streamer`.

## 2. Data Structures, Memory Layout & Alignment
`template <typename Payload> struct alignas(slabflux::core::CACHE_LINE_SIZE) wire_frame_lsn`

- **Compile-time constraints**:
  - `static_assert(std::is_trivially_copyable_v<Payload>, ...)` — Enforces zero-copy DMA/SHM transferability.
  - `static_assert(std::is_standard_layout_v<Payload>, ...)` — Enforces binary layout stability across compilation units.
- **32-byte strictly aligned header**:
  - `uint64_t lsn` — Logical Sequence Number assigned at ingress.
  - `uint64_t ingress_ts` — Hardware/kernel timestamp in nanoseconds.
  - `uint32_t cluster_id` — Authoritative cluster routing identifier.
  - `uint32_t client_id` — Source client identifier.
  - `uint32_t length` — Active payload byte length.
  - `uint16_t type_id` — Frame discriminator (`0`: Domain, `1`: Control).
  - `uint16_t reserved_pad` — Explicit padding to align the header to 32 bytes.
- **Body & integrity trailer**:
  - Anonymous `union` containing `Payload payload` (inline domain data) or `uint64_t control` (administrative signal data).
  - `uint64_t checksum` — Hardware-accelerated CRC field for physical-layer/packet corruption detection.
- **False-sharing prevention**: `alignas(slabflux::core::CACHE_LINE_SIZE)` (64-byte alignment) prevents cross-core cache-line bouncing on SPSC/SHM ring slots.

## 3. Algorithms, Concurrency & Invariants
- **Hardware-Accelerated Header Validation (`validate_header_integrity`)**: Casts `this` to `const uint64_t*` and feeds the first 4 `uint64_t` words (the 32-byte header) through four sequential SSE4.2 `_mm_crc32_u64` instructions, returning `crc != 0`.
- **Zero-Copy Parity**: Memory layout matches the wire format directly, eliminating marshalling overhead.

## 4. Public API & Signatures
```cpp
namespace slabflux::net {
    template <typename Payload>
    struct alignas(slabflux::core::CACHE_LINE_SIZE) wire_frame_lsn {
        static constexpr size_t total_size();
        [[nodiscard]] inline bool validate_header_integrity() const noexcept;
    };
}
```
- `total_size`: Returns `sizeof(wire_frame_lsn<Payload>)` at compile time.
- `validate_header_integrity`: Computes the SSE4.2 CRC32C over the 32-byte header and returns `true` if non-zero.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
