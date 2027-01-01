# SlabFlux Core: Wire Frame LSN ([`wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp))

## 1. Architectural Overview
Namespace: `slabflux::core`

Standard network and storage serialization formats—as well as `#pragma pack(1)` structs—introduce CPU parsing overhead, dynamic allocations, or unaligned memory accesses that stall SIMD pipelines and cause false sharing across CPU cores. `wire_frame_lsn<T>` avoids these penalties by defining a 64-byte cache-line-aligned, trivially copyable binary envelope for inter-node network traffic, Shared Memory (SHM) transport, and durable journal entries.

Built around zero-copy binary parity, `wire_frame_lsn<T>` maintains a bit-identical layout across in-memory, NIC/`io_uring` wire, and disk representations. Upstream transport and `io_uring` layers cast raw buffers directly into `wire_frame_lsn<T>` via `reinterpret_cast` without serialization or deserialization overhead, while downstream subsystems such as `durable_journal`, `vector_lane_engine`, and the Replay Saga consume its `cluster_id`, `type_id`, and 8-byte-aligned `lsn` header as the baseline for distributed causality and bit-perfect replay reconstruction.

## 2. Data Structures, Memory Layout & Alignment
- **`template<typename T> struct alignas(slabflux::core::CACHE_LINE_SIZE) wire_frame_lsn`**
  - Compile-time constraint: `static_assert(std::is_trivially_copyable_v<T>, "Payload must be strictly mechanical/POD");`
  - Alignment: `alignas(slabflux::core::CACHE_LINE_SIZE)` (64-byte L1 cache-line boundary) to prevent misaligned loads and false sharing across cache lines.
  - Fields (total 16-byte header + `T payload`, explicitly padded without `#pragma pack(1)`):
    - `uint32_t cluster_id` — Routing identifier replacing legacy magic numbers.
    - `uint16_t type_id` — Compile-time fixed type identifier.
    - `uint16_t reserved_pad` — Explicit 16-bit padding to maintain 64-bit alignment for `lsn`.
    - `uint64_t lsn` — Global deterministic timestamp / Logical Sequence Number used by the Replay Saga and `durable_journal`.
    - `T payload` — Deterministic, trivially copyable payload data.

## 3. Algorithms, Concurrency & Invariants
- **Binary Parity & Zero-Copy Parsing:** Because `wire_frame_lsn<T>` avoids `#pragma pack(1)` and aligns `lsn` on an 8-byte boundary via `reserved_pad`, hardware memory alignment invariants are preserved, preventing CPU stalls in `vector_lane_engine` and SIMD pipelines.
- **Causal Journal Anchor:** Acts as the structural foundation for `durable_journal`, providing indexed headers (`cluster_id`, `type_id`, `lsn`) required to rebuild historical state machines deterministically.
- **Type Safety:** Any non-trivially-copyable `T` triggers a compile-time `static_assert` failure.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    template<typename T>
    struct alignas(slabflux::core::CACHE_LINE_SIZE) wire_frame_lsn {
        static_assert(std::is_trivially_copyable_v<T>, "Payload must be strictly mechanical/POD");
        uint32_t cluster_id;
        uint16_t type_id;
        uint16_t reserved_pad;
        uint64_t lsn;
        T payload;
    };
}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
