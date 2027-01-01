# Foundation: IPC Shared Memory Bridge ([`slabflux/bridge/shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp))

## 1. Theoretical & Hardware Foundation
`shm_bridge` provides zero-copy, lock-free Inter-Process Communication (IPC) by overlaying a `slabflux::core::spsc_ring_conduit<EventType, Capacity>` directly onto a page-aligned shared-memory mapping across OS process boundaries.

Key systems mechanisms:
- **Page-Aligned Physical Mapping & Locking**: `total_size_` is rounded up to a 4096-byte `PAGE_SIZE` boundary. On POSIX, the mapping uses `::mmap` with `MAP_SHARED | MAP_POPULATE | MAP_LOCKED` to pre-fault pages immediately and pin them into physical RAM (preventing kernel swap transitions), with a fallback to `MAP_SHARED | MAP_POPULATE` if `ulimit -l` restricts `mlock`.
- **Zero-Indirection Conduit Access**: The `creator` initializes the shared `spsc_ring_conduit` in-place via placement `new` on `mapped_mem_`, and `wire()` returns a direct reference (`*reinterpret_cast<...>(mapped_mem_)`) with `SLAB_FORCE_INLINE` to eliminate extra pointer indirection.
- **Deterministic Lifecycle**: The `creator` unlinks stale segments before `O_CREAT | O_RDWR | O_EXCL` creation and explicitly invokes `wire().~spsc_ring_conduit()` and `::shm_unlink` on destruction; `joiner` opens the existing segment with `O_RDWR`.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/bridge/shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp) (namespaces `slabflux::io`, `slabflux::bridge`)
- **Verified Symbols & Invariants:**
  - `slabflux::io::ipc_role`: `enum class ipc_role : uint8_t { creator, joiner }`.
  - `slabflux::bridge::shm_bridge<EventType, Capacity>` (`alignas(64)`):
    - `PAGE_SIZE = 4096`; non-copyable (`shm_bridge(const shm_bridge&) = delete`, `operator=` deleted).
    - Fixed `char shm_name_[256]` buffer (avoids heap tracking overhead).
    - POSIX (`#ifndef _WIN32`): `::shm_unlink`, `::shm_open`, `::ftruncate`, `::mmap` (`MAP_SHARED | MAP_POPULATE | MAP_LOCKED`, fallback `MAP_SHARED | MAP_POPULATE`), `::munmap`, `::close`.
    - Windows (`#else`): `CreateFileMappingA`, `OpenFileMappingA`, `MapViewOfFile`, `UnmapViewOfFile`, `CloseHandle`, setting `error_state_` (`5` or `6`) on failure.
    - `wire()` (`SLAB_FORCE_INLINE`) returns `slabflux::core::spsc_ring_conduit<EventType, Capacity>&`.
    - `get_error_state()` (`SLAB_FORCE_INLINE`) returns `uint8_t`.

## 3. References
1. **Drepper, U.** (2007). *What Every Programmer Should Know About Memory*. Red Hat, Inc. (Shared Memory architectures and hardware cache alignment).
2. **Intel Corporation**. *Intel 64 and IA-32 Architectures Optimization Reference Manual*.
3. **Kemerlis, R. B., et al.** (2014). *ret2dir: Rethinking Kernel Isolation*. USENIX Security Symposium. (Shared memory and virtual address space considerations).
