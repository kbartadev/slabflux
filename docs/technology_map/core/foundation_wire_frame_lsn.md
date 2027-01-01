# Foundation: wire_frame_lsn.hpp

**Header:** [`include/slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp)

## 1. Theoretical & Hardware Foundation
- **Zero-Copy Binary Parity**: In low-latency shared-memory (SHM) IPC and deterministic journaling, serialization and deserialization steps introduce CPU overhead and memory copies. Defining a wire-stable C++ struct whose in-memory representation matches its wire/disk layout allows direct `memcpy` or DMA/ring-buffer transfer without marshaling.
- **Explicit Alignment Without Packed Misalignment**: Using `#pragma pack(1)` can produce unaligned multi-byte fields, causing split-load/split-store penalties across cache-line boundaries and undefined behavior on strict-alignment architectures. Instead, explicit padding fields (`uint16_t reserved_pad`) align subsequent 64-bit fields naturally while `alignas(CACHE_LINE_SIZE)` aligns each frame to cache-line boundaries to prevent false sharing between adjacent frames.
- **Total Event Ordering via LSN**: Assigning a 64-bit Logical Sequence Number (`lsn`) to every frame establishes a deterministic total order independent of wall-clock skew, enabling bit-identical replay and state reconstruction.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp) (depends on `slabflux/core/hot_path_alignment.hpp` for `slabflux::core::CACHE_LINE_SIZE`).
- **Verified Symbols & Invariants**:
  - `template<typename T> struct alignas(slabflux::core::CACHE_LINE_SIZE) wire_frame_lsn`: Cache-line-aligned envelope in `namespace slabflux::core`.
  - `static_assert(std::is_trivially_copyable_v<T>, "Payload must be strictly mechanical/POD")`: Enforces at compile time that `T` has no non-trivial copy/move semantics or vtables, preserving bitwise copyability.
  - **Layout fields**:
    - `uint32_t cluster_id`: Routing / cluster identifier.
    - `uint16_t type_id`: Compile-time fixed type identifier.
    - `uint16_t reserved_pad`: Explicit 16-bit padding so `lsn` starts on a 64-bit boundary.
    - `uint64_t lsn`: Global deterministic Logical Sequence Number.
    - `T payload`: Trivially copyable payload data.

## 3. References
1. Lamport, Leslie. "Time, Clocks, and the Ordering of Events in a Distributed System", Communications of the ACM, 1978.
2. Kleppmann, Martin. "Designing Data-Intensive Applications", O'Reilly Media, 2017.
