# SlabFlux SYS: Immutable Config ([`slabflux/sys/immutable_config.hpp`](../../../include/slabflux/sys/immutable_config.hpp))

## Background & Purpose

- **Why It Exists (The Problem):** Dynamic configuration objects (`std::string`, `std::map`, heap-allocated trees, or parsed JSON/YAML) vary in memory layout across builds and environments, allocate on the heap, and cannot be hashed or persisted as raw bytes to guarantee identical cluster-wide state at startup.
- **What It Is For & Where It Fits:** `immutable_config.hpp` defines `slabflux::sys::config`, a fixed-size, 64-byte cache-line-aligned POD struct (`node_id`, `listen_ip`, `listen_port`, `max_memory_bytes`, `cluster_secret[32]`) that represents the engine's hermetic boot configuration. Because its layout is fixed and bit-identical across environments (when zero-initialized), it can be hashed and written directly to the Journal at LSN 0 to anchor deterministic replay and cluster configuration verification. Engineers should use this struct—always zero-initialized—for immutable node identity and cluster-boot parameters rather than dynamic config containers.

## 1. Architectural Overview
Namespace: `slabflux::sys`

`immutable_config.hpp` defines `slabflux::sys::config`, a fixed-size, plain-old-data (POD) configuration block. Per its documentation, this block is hashed and recorded in the Journal at LSN 0 and is structured to remain bit-identical across environments.

## 2. Dependencies
- Standard library: `<cstdint>`, `<string_view>`
- Internal dependencies: None

## 3. Data Structures & Memory Layout

### `slabflux::sys::config`
```cpp
struct alignas(64) config {
    uint16_t node_id;
    uint32_t listen_ip;
    uint16_t listen_port;
    uint64_t max_memory_bytes;
    char     cluster_secret[32];
};
```

#### Field Layout & Alignment
- **Alignment:** `alignas(64)` (64-byte cache-line aligned).
- **Fields (in declaration order):**
  1. `uint16_t node_id` (2 bytes, offset 0)
  2. *2 bytes implicit padding* (aligning `listen_ip` to 4 bytes)
  3. `uint32_t listen_ip` (4 bytes, offset 4)
  4. `uint16_t listen_port` (2 bytes, offset 8)
  5. *6 bytes implicit padding* (aligning `max_memory_bytes` to 8 bytes)
  6. `uint64_t max_memory_bytes` (8 bytes, offset 16)
  7. `char cluster_secret[32]` (32 bytes, offset 24..55)
  8. *8 bytes tail padding* (from `alignas(64)`)
- **Total Size:** 64 bytes (`sizeof(config) == 64`, `alignof(config) == 64`).

## 4. Invariants & Notes
- **Deterministic Hashing / Padding:** Because `config` contains implicit padding bytes (offsets 2..3, 10..15, and 56..63), instances hashed as raw bytes (e.g., for Journal LSN 0) must be zero-initialized (such as via `{}`) so padding bytes have deterministic values.
