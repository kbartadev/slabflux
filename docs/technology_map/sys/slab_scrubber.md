# SlabFlux Sys: Slab Scrubber ([`slabflux/sys/slab_scrubber.hpp`](../../../include/slabflux/sys/slab_scrubber.hpp))

## 1. Architectural Overview
Long-lived in-memory pools are susceptible to Silent Data Corruption (SDC) from bit flips or stray writes that go undetected until hot-path logic consumes corrupted state. Running full-segment checksums on hot paths adds prohibitive CPU overhead, whereas omitting background checks allows silent corruption to propagate across compute stages.

The `slab_scrubber` class in namespace `slabflux::sys` addresses this by providing proactive background memory integrity verification over quiescent SlabFlux memory segments. Intended to be invoked periodically via `scrub_segment()` from a background management or monitoring thread on memory ranges that are not being concurrently mutated, it detects SDC before corrupted regions are consumed by hot-path compute logic. It delegates hardware-accelerated SSE4.2 CRC32-C checksum computation to `slabflux::core::integrity_validator` and reports any mismatches to `slabflux::core::handle_critical_error()`.

## 2. Data Structures & Memory Layout
`slab_scrubber` is a stateless class with no member fields. It delegates checksum computation and critical error handling to `slabflux::core::integrity_validator` and `slabflux::core::handle_critical_error` defined in [`slabflux/core/integrity_validator.hpp`](../../../include/slabflux/core/integrity_validator.hpp).

## 3. Algorithms & Invariants
`scrub_segment(void* start, size_t len, uint64_t expected_hash)`:
1. Computes the current checksum of `[start, start + len)` via `core::integrity_validator::compute_checksum(start, len)`, which delegates to `compute_crc32c(data, len)`.
2. `compute_crc32c` initializes `crc = 0xFFFFFFFF`, processes 16-byte chunks using pipelined SSE4.2 `_mm_crc32_u64` intrinsics, handles an optional 8-byte chunk, and folds any remaining `1..7` tail bytes branchlessly via `std::memcpy` and a bit-width mask `(1ULL << (remaining * 8)) - 1`.
3. Compares `current_hash` against `expected_hash`.
4. If `current_hash != expected_hash`, invokes `core::handle_critical_error("Slab Corruption Detected!")` to trigger a critical alert/failover.

**Concurrency Invariant**: The caller must ensure that the target memory range `[start, start + len)` is not concurrently mutated while `scrub_segment()` computes its checksum so that `expected_hash` remains valid.

## 4. Public API & Usage
- `void slabflux::sys::slab_scrubber::scrub_segment(void* start, size_t len, uint64_t expected_hash)`: Computes the hardware CRC32-C checksum of `[start, start + len)` and invokes `core::handle_critical_error("Slab Corruption Detected!")` if it does not match `expected_hash`.

## 5. Linked Headers & Related Docs
- Headers:
  - [`slabflux/sys/slab_scrubber.hpp`](../../../include/slabflux/sys/slab_scrubber.hpp)
  - [`slabflux/core/integrity_validator.hpp`](../../../include/slabflux/core/integrity_validator.hpp)
- Related Docs:
  - [Sys Index](sys.index.md)
  - [Sys Blueprint](blueprint_sys.md)
  - [Sys Foundation](foundation_sys.md)
