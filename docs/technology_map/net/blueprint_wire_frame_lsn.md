# Blueprint: wire_frame_lsn.hpp

**Header:** [`include/slabflux/net/wire_frame_lsn.hpp`](../../../include/slabflux/net/wire_frame_lsn.hpp)

## 1. Architectural Role
`wire_frame_lsn` defines the cache-line-aligned network and shared-memory (SHM) wire envelope in `slabflux::net`. It pairs a 32-byte causal routing header (carrying an authoritative Logical Sequence Number and ingress timestamp) with an inline trivially-copyable payload or control marker, enabling zero-copy SHM and `io_uring` transport without intermediate serialization.

## 2. Core Components & API Quick-Reference
- **`template <typename Payload> struct alignas(slabflux::core::CACHE_LINE_SIZE) wire_frame_lsn`** (`namespace slabflux::net`):
  - **Compile-Time Constraints:**
    - `static_assert(std::is_trivially_copyable_v<Payload>)`
    - `static_assert(std::is_standard_layout_v<Payload>)`
  - **32-Byte Header Fields:**
    - `uint64_t lsn` — Logical Sequence Number assigned at ingress.
    - `uint64_t ingress_ts` — Ingress timestamp.
    - `uint32_t cluster_id` — Authoritative routing/cluster identifier.
    - `uint32_t client_id` — Source client identifier.
    - `uint32_t length` — Active payload byte length.
    - `uint16_t type_id` — `0`: Domain, `1`: Control.
    - `uint16_t reserved_pad` — Explicit padding to the 32-byte header boundary.
  - **Body & Integrity:**
    - `union { Payload payload; uint64_t control; };` — Inline domain payload or administrative control value.
    - `uint64_t checksum` — Trailing checksum field.
  - **Methods:**
    - `static constexpr size_t total_size()` — Returns `sizeof(wire_frame_lsn<Payload>)`.
    - `[[nodiscard]] inline bool validate_header_integrity() const noexcept` — Computes SSE4.2 `_mm_crc32_u64` across the four `uint64_t` words of the 32-byte header and returns `crc != 0`.

## 3. Integration & Constraints
- **Alignment & Binary Layout:** Aligned to `slabflux::core::CACHE_LINE_SIZE` (64 bytes). `Payload` must be both trivially copyable and standard-layout so the in-memory representation matches the wire format.
- **ISA Requirement:** `validate_header_integrity()` uses SSE4.2 `_mm_crc32_u64` (`<nmmintrin.h>`).
- **Ingress Integration:** `server_ingress::execute_valid_ingress` casts `io_uring` CQE user data to `wire_frame_lsn<char>*` and populates `lsn` and `ingress_ts` directly in place.
- **Related Files:**
  - Header: [`include/slabflux/net/wire_frame_lsn.hpp`](../../../include/slabflux/net/wire_frame_lsn.hpp)
  - Sibling & Foundation Docs: [`wire_frame_lsn.md`](wire_frame_lsn.md), [`foundation_wire_frame_lsn.md`](foundation_wire_frame_lsn.md), [`blueprint_server_ingress.md`](blueprint_server_ingress.md)
