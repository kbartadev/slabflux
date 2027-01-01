# SlabFlux Sys: Integrity Seal ([`integrity_seal.hpp`](../../../include/slabflux/integrity_seal.hpp), [`integrity_guard.hpp`](../../../include/slabflux/core/integrity_guard.hpp))

## Background & Purpose

- **Why It Exists (The Problem):** In replicated or deterministic engines operating over raw memory-mapped and zero-copy buffers, silent memory corruption, cosmic-ray bit flips, or logic divergence between nodes can go undetected until state corruption compounds. Computing cryptographic hashes (e.g., SHA-256) on every hot-path cycle, however, is far too expensive for sub-microsecond budgets.
- **What It Is For & Where It Fits:** `integrity_seal` maintains a lightweight, single-threaded rolling 64-bit checksum (`running_hash_`) updated each cycle via the hardware SSE4.2 `_mm_crc32_u64` instruction over the current Log Sequence Number (`lsn`) and `state_delta`. Downstream verification logic in `slabflux::security::judge` (`judge::verify`) compares `integrity_seal` instances across replicas to detect state divergence immediately. Alongside `integrity_guard` (which provides memory-bounds canary protection), engineers should use `integrity_seal` on the deterministic compute thread whenever cycle-by-cycle state equivalence must be verified cheaply.

## 1. Architectural Overview
Namespace: `slabflux::core`

Because the SlabFlux deterministic core relies on raw memory mapping, zero-copy buffers, and deterministic state transitions, silent data corruption or divergence across nodes must be detected immediately. `integrity_seal` maintains a lightweight rolling 64-bit hardware CRC32C checksum over each cycle's Log Sequence Number (LSN) and state delta.

A companion module, `integrity_guard` (`integrity_guard.hpp`), provides memory-bounds canary protection around hot-path allocations.

## 2. Data Structures, Memory Layout & Alignment
### `class integrity_seal`
- `uint64_t running_hash_{0xBAADF00D};` — Rolling 64-bit integrity accumulator initialized to `0xBAADF00D`.

No special alignment attributes or dynamic allocations are used; the class occupies 8 bytes.

## 3. Algorithms, Concurrency & Invariants
### Hardware CRC32 Rolling Hash
`update(uint64_t lsn, uint64_t state_delta) noexcept` folds both 64-bit inputs sequentially into `running_hash_` using the SSE4.2 `_mm_crc32_u64` intrinsic:
1. `running_hash_ = _mm_crc32_u64(running_hash_, lsn);`
2. `running_hash_ = _mm_crc32_u64(running_hash_, state_delta);`

`integrity_seal` is non-atomic and intended for single-threaded ownership on the deterministic compute thread.

## 4. Public API & Signatures
```cpp
namespace slabflux::core {
    class integrity_seal {
    public:
        inline void update(uint64_t lsn, uint64_t state_delta) noexcept;
        inline uint64_t get_seal() const noexcept;
    };
}
```
- `update(uint64_t lsn, uint64_t state_delta) noexcept` — Folds `lsn` and `state_delta` into `running_hash_` via `_mm_crc32_u64`.
- `get_seal() const noexcept` — Returns the current 64-bit rolling `running_hash_`.
