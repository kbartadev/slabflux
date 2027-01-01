# Blueprint: wire_frame_lsn.hpp

**Header:** [`include/slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp)

## 1. Architectural Role
Defines the binary-stable, cache-line-aligned wire and journal envelope (`slabflux::core::wire_frame_lsn<T>`) used for zero-copy shared memory (SHM) and durable journal transport, binding each trivially copyable payload to a routing cluster ID, type identifier, and authoritative Log Sequence Number (LSN).

## 2. Core Components & API Quick-Reference
- `template<typename T> struct alignas(slabflux::core::CACHE_LINE_SIZE) wire_frame_lsn` (`slabflux::core`):
  - Enforces `static_assert(std::is_trivially_copyable_v<T>, "Payload must be strictly mechanical/POD")`.
  - Fields (in declaration order):
    - `uint32_t cluster_id` — routing / cluster identifier.
    - `uint16_t type_id` — compile-time fixed type identifier.
    - `uint16_t reserved_pad` — explicit 16-bit padding for 64-bit alignment of `lsn`.
    - `uint64_t lsn` — global deterministic sequence number / timestamp.
    - `T payload` — trivially copyable payload.

## 3. Integration & Constraints
- **No `#pragma pack(1)`**: Uses explicit `reserved_pad` and `alignas(CACHE_LINE_SIZE)` so `lsn` is naturally 8-byte aligned and frames align to 64-byte cache lines without unaligned-access penalties.
- **POD Requirement**: `T` must satisfy `std::is_trivially_copyable_v<T>` (no pointers to external heap state, virtual tables, or non-trivial destructors).
- **Binary Parity**: Assumes identical endianness and struct ABI between writer and reader (SHM / journal).
- **Headers & Sibling Docs**: [`wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp), [`wire_frame_lsn.md`](./wire_frame_lsn.md), [`foundation_wire_frame_lsn.md`](./foundation_wire_frame_lsn.md).
