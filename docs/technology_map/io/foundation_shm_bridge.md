# Foundation: shm_bridge.hpp

**Header:** [`include/slabflux/bridge/shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp)

## 1. Theoretical & Hardware Foundation

- **Cross-Process Shared Memory Mapping:** Two independent processes share a single lock-free `spsc_ring_conduit<EventType, Capacity>` by mapping the same named shared memory object into both virtual address spaces. On POSIX systems, the `creator` unlinks any stale segment, creates it with `shm_open(O_CREAT | O_RDWR | O_EXCL)`, sizes it via `ftruncate`, and maps it with `mmap`. On Windows, it uses `CreateFileMappingA` / `OpenFileMappingA` and `MapViewOfFile`.
- **Page-Aligned Sizing, Pre-Faulting, and Pinning:** The mapped region size is rounded up to an exact 4096-byte `PAGE_SIZE` boundary. On POSIX, `mmap` is requested with `MAP_SHARED | MAP_POPULATE | MAP_LOCKED` (falling back to `MAP_SHARED | MAP_POPULATE` if `RLIMIT_MEMLOCK` restricts locking) to pre-fault page tables upfront and prevent swap-out latency spikes on the hot path.
- **Zero-Indirection Placement:** The `creator` constructs the `spsc_ring_conduit` in-place via placement `new` at the base of the mapped region and explicitly invokes its destructor on teardown, while `wire()` returns a direct reference with no extra pointer indirection.

## 2. Grounding in Codebase

- **Verified Header:** [`include/slabflux/bridge/shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp)
- **Verified Symbols & Invariants:**
  - `slabflux::io::ipc_role`: `enum class ipc_role : uint8_t { creator, joiner }`.
  - `slabflux::bridge::shm_bridge<EventType, Capacity>` (`alignas(64)`):
    - `PAGE_SIZE = 4096`; `total_size_` rounds `sizeof(slabflux::core::spsc_ring_conduit<EventType, Capacity>)` up to a multiple of `PAGE_SIZE`.
    - `shm_bridge(const std::string& name, io::ipc_role role)`: validates non-empty name, opens/maps the segment, and placement-constructs `spsc_ring_conduit<EventType, Capacity>` when `role == io::ipc_role::creator`.
    - `~shm_bridge()`: calls `wire().~spsc_ring_conduit()` when `creator`, unmaps (`munmap` / `UnmapViewOfFile`), closes descriptors/handles, and calls `shm_unlink` on POSIX when `creator`.
    - `get_error_state() const noexcept`: returns `error_state_` (`0` on success; `5` or `6` on Windows mapping failures).
    - `wire() noexcept`: returns `slabflux::core::spsc_ring_conduit<EventType, Capacity>&` cast directly from `mapped_mem_`.

## 3. References

1. **Mellor-Crummey, J. M.** (1991). *Concurrent Queue Operations*. (Lock-free queues across process boundaries).
2. **Stevens, W. R.** (2013). *UNIX Network Programming, Volume 2: Interprocess Communications*.
