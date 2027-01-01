# Foundation: LSN Engine

## 1. Theoretical & Hardware Foundation

Deterministic event-sourced and replicated systems require a total ordering of state transitions independent of wall-clock skew across threads or nodes. A monotonically increasing Logical Sequence Number (LSN) provides a causal ordering key for replay, durability watermarks, and state verification:
- **Zero-Copy Binary Wire Envelopes**: Aligning wire/SHM envelopes to a 64-byte cache-line boundary (`alignas(64)`) with explicit padding avoids `#pragma pack(1)` unaligned-access penalties while maintaining bit-identical memory, SHM, and journal layouts for trivially copyable (`POD`) payloads.
- **Hardware-Accelerated Header Integrity**: Computing CRC32C over fixed-width 64-bit header words via x86 SSE4.2 `_mm_crc32_u64` intrinsics detects header corruption in a few cycles without lookup tables.
- **Wait-Free Progress & State Publication**: Publishing the latest `current_lsn`, `state_hash`, and `last_tsc` (`__rdtsc()`) into a cache-line-aligned heartbeat struct with a trailing `std::memory_order_release` store allows external observers to sample consistent progress without locking the compute path.

## 2. Grounding in Codebase

- **Headers:**
  - [`include/slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp)
  - [`include/slabflux/net/wire_frame_lsn.hpp`](../../../include/slabflux/net/wire_frame_lsn.hpp)
  - [`include/slabflux/sys/lsn_heartbeat.hpp`](../../../include/slabflux/sys/lsn_heartbeat.hpp)
- **Verified Symbols & Invariants:**
  - `template<typename T> struct alignas(slabflux::core::CACHE_LINE_SIZE) slabflux::core::wire_frame_lsn` (`core/wire_frame_lsn.hpp`):
    - Enforces `std::is_trivially_copyable_v<T>`.
    - Fields: `uint32_t cluster_id`, `uint16_t type_id`, `uint16_t reserved_pad`, `uint64_t lsn`, `T payload`.
  - `template<typename Payload> struct alignas(slabflux::core::CACHE_LINE_SIZE) slabflux::net::wire_frame_lsn` (`net/wire_frame_lsn.hpp`):
    - Enforces `std::is_trivially_copyable_v<Payload>` and `std::is_standard_layout_v<Payload>`.
    - 32-byte aligned header (`uint64_t lsn`, `uint64_t ingress_ts`, `uint32_t cluster_id`, `uint32_t client_id`, `uint32_t length`, `uint16_t type_id`, `uint16_t reserved_pad`), `union { Payload payload; uint64_t control; }`, and `uint64_t checksum`.
    - `validate_header_integrity() const noexcept`: computes CRC32C over the four 64-bit header words using `_mm_crc32_u64`.
  - `struct alignas(64) slabflux::sys::lsn_heartbeat` and `publish_progress(...)` (`lsn_heartbeat.hpp`):
    - Atomics `current_lsn`, `state_hash`, and `last_tsc`.
    - `publish_progress` stores `current_lsn` and `state_hash` with `memory_order_relaxed` and `last_tsc` (`__rdtsc()`) with `memory_order_release`.

## 3. References

1. Lamport, Leslie. "Time, Clocks, and the Ordering of Events in a Distributed System", Communications of the ACM, 1978.
2. Kleppmann, Martin. "Designing Data-Intensive Applications", O'Reilly Media, 2017.
