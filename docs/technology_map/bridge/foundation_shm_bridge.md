# Foundation: shm_bridge.hpp

**Header:** [`include/slabflux/bridge/shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp)

## 1. Theoretical & Hardware Foundation
`shm_bridge` establishes a zero-allocation, cross-process shared-memory transport by mapping a lock-free single-producer/single-consumer ring (`slabflux::core::spsc_ring_conduit`) directly into a shared virtual address range.

Key systems mechanisms:
- **Page Rounding & Pre-Faulting**: The backing region is rounded up to an exact 4096-byte `PAGE_SIZE` boundary. On POSIX systems, `::mmap` is invoked with `MAP_SHARED | MAP_POPULATE | MAP_LOCKED` to pre-fault page-table entries at setup time and pin pages in physical RAM (avoiding swap-in latency on the hot path), falling back to `MAP_SHARED | MAP_POPULATE` if process `mlock` limits (`ulimit -l`) prevent locking.
- **Zero-Indirection Overlay**: The creator constructs `spsc_ring_conduit<EventType, Capacity>` in-place via placement `new` on `mapped_mem_`, and `wire()` returns a direct reference by casting `mapped_mem_` without extra pointer indirection.
- **Fixed-Buffer Naming**: `shm_name_` is stored in a fixed `char[256]` array to avoid heap tracking overhead after construction.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/bridge/shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp) (namespaces `slabflux::io`, `slabflux::bridge`)
- **Verified Symbols & Invariants:**
  - `slabflux::io::ipc_role`: `enum class ipc_role : uint8_t { creator, joiner }`.
  - `slabflux::bridge::shm_bridge<EventType, Capacity>` (`alignas(64)`):
    - Non-copyable (`shm_bridge(const shm_bridge&) = delete`, `operator=` deleted).
    - `total_size_` computed from `sizeof(slabflux::core::spsc_ring_conduit<EventType, Capacity>)` rounded up to `PAGE_SIZE = 4096`.
    - POSIX path: `::shm_unlink` + `::shm_open(..., O_CREAT | O_RDWR | O_EXCL, 0666)` and `::ftruncate` for `creator`; `::shm_open(..., O_RDWR, 0666)` for `joiner`; `::mmap` with `MAP_SHARED | MAP_POPULATE | MAP_LOCKED` (with `MAP_SHARED | MAP_POPULATE` fallback).
    - Windows path: `CreateFileMappingA` / `OpenFileMappingA` and `MapViewOfFile`, recording `error_state_` (`5` or `6`) on failure.
    - Destructor invokes `wire().~spsc_ring_conduit()` and `::shm_unlink(shm_name_)` when `role_ == io::ipc_role::creator`.
    - `wire()` (`SLAB_FORCE_INLINE`) returns `slabflux::core::spsc_ring_conduit<EventType, Capacity>&`.
    - `get_error_state()` (`SLAB_FORCE_INLINE`) returns `uint8_t`.

## 3. References
1. Stevens, W. Richard. *UNIX Network Programming, Volume 2: Interprocess Communications*, Prentice Hall.
2. Linux man-pages. `mmap(2)`, `shm_open(3)`.
