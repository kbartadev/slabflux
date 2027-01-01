# SlabFlux I/O: SHM Bridge ([`slabflux/bridge/shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Naive shared-memory IPC implementations often rely on heap-allocated metadata, unpinned pages that trigger minor page faults during hot-path access, or kernel `futex`/semaphore synchronization that reintroduces context switches on every message.
- **What It Is For & Where It Fits:** `shm_bridge` (`slabflux::bridge`) is the cross-process memory-mapping and lifecycle substrate underlying `shm_ingress` and SlabFlux's other `shm_*` transports. It creates or joins a page-aligned OS shared memory segment (`shm_open`/`mmap` with `MAP_POPULATE | MAP_LOCKED` on POSIX; `CreateFileMappingA`/`MapViewOfFile` on Windows), placement-constructs a `slabflux::core::spsc_ring_conduit` in-place for the `creator`, and exposes direct zero-indirection access via `wire()`. Use it as the foundational IPC transport primitive whenever two co-located processes need a pre-faulted, lock-free SPSC ring in shared physical RAM.

## 1. Architectural Overview
- **Namespaces**: `slabflux::io` (`ipc_role`) and `slabflux::bridge` (`shm_bridge`).
- **Role in SlabFlux**: `shm_bridge` is the zero-allocation cross-process shared memory interconnect that maps a `slabflux::core::spsc_ring_conduit<EventType, Capacity>` into identical physical RAM across two co-located processes on the same host.
- **Execution & Memory Model**: On POSIX (`#ifndef _WIN32`), uses `shm_open`, `ftruncate`, and `mmap` with `MAP_SHARED | MAP_POPULATE | MAP_LOCKED` (with a fallback to `MAP_SHARED | MAP_POPULATE` if `mlock` privileges are restricted) to fault and pin pages into physical RAM. On Windows, uses `CreateFileMappingA` / `OpenFileMappingA` and `MapViewOfFile`. The `creator` constructs the `spsc_ring_conduit` in-place via placement `new`.
- **Concurrency Model**: Relies on cross-process cache-coherent atomics inside `spsc_ring_conduit` with zero kernel semaphores (`futex`) on the data path.

## 2. Data Structures, Memory Layout & Alignment

### `enum class ipc_role : uint8_t` (`slabflux::io`)
Defines the shared memory initialization role:
- `creator`: Unlinks any stale segment (POSIX), creates and truncates the shared memory object, and runs placement `new` / explicit destructor on the `spsc_ring_conduit`.
- `joiner`: Opens and maps the existing shared memory object without re-initializing or unlinking it.

### `template <typename EventType, size_t Capacity> class alignas(64) shm_bridge` (`slabflux::bridge`)
- `static constexpr std::size_t PAGE_SIZE = 4096`: Hardware page granularity used for size rounding.
- `std::size_t total_size_{0}`: `sizeof(slabflux::core::spsc_ring_conduit<EventType, Capacity>)` rounded up to an exact multiple of `PAGE_SIZE` via `(total_size_ + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1)`.
- `void* mapped_mem_{nullptr}`: Base virtual address of the mapped shared memory region.
- `io::ipc_role role_`: Ownership role (`creator` or `joiner`).
- `uint8_t error_state_{0}`: Non-throwing error code used on Windows mapping failure (`5` for `CreateFileMappingA`/`OpenFileMappingA` failure, `6` for `MapViewOfFile` failure).
- `char shm_name_[256]{0}`: Fixed-size buffer storing the segment name, avoiding heap tracking overhead from `std::string`.
- Platform handles: `int shm_fd_{-1}` (POSIX) or `HANDLE hMapFile_{nullptr}` (Windows).
- Copy construction and copy assignment are deleted (`shm_bridge(const shm_bridge&) = delete;`, `shm_bridge& operator=(const shm_bridge&) = delete;`).

## 3. Algorithms, Concurrency & Invariants
1. **Validation & Sizing**: Rejects an empty `name` with `std::invalid_argument`. Computes `total_size_` aligned to `4096` bytes.
2. **Segment Lifecycle (POSIX)**:
   - `creator`: Calls `::shm_unlink(shm_name_)`, opens with `O_CREAT | O_RDWR | O_EXCL` (`0666`), and resizes via `::ftruncate`. Throws `std::runtime_error` on failure.
   - `joiner`: Opens with `O_RDWR` (`0666`). Throws `std::runtime_error` on failure.
   - Maps with `PROT_READ | PROT_WRITE` and `MAP_SHARED | MAP_POPULATE | MAP_LOCKED`; if `MAP_FAILED`, retries without `MAP_LOCKED`. Throws `std::runtime_error` if still `MAP_FAILED` or `nullptr`.
3. **In-Place Conduit Construction & Teardown**:
   - `creator` executes `new (mapped_mem_) slabflux::core::spsc_ring_conduit<EventType, Capacity>();` after mapping.
   - `~shm_bridge() noexcept`: If `mapped_mem_` is valid (`!= nullptr` and `!= MAP_FAILED`), `creator` explicitly invokes `wire().~spsc_ring_conduit()`. Unmaps memory, closes the descriptor/handle, and (`creator` on POSIX) calls `::shm_unlink(shm_name_)`.
4. **Zero-Indirection Access**: `wire()` casts `mapped_mem_` directly to `spsc_ring_conduit<EventType, Capacity>&` via `reinterpret_cast`.

## 4. Public API & Signatures
- **Constructor**:
  ```cpp
  explicit shm_bridge(const std::string& name, io::ipc_role role)
  ```
- **Destructor**:
  ```cpp
  ~shm_bridge() noexcept
  ```
- **Error State Accessor**:
  ```cpp
  [[nodiscard]] SLAB_FORCE_INLINE uint8_t get_error_state() const noexcept
  ```
- **Conduit Accessor**:
  ```cpp
  [[nodiscard]] SLAB_FORCE_INLINE slabflux::core::spsc_ring_conduit<EventType, Capacity>& wire() noexcept
  ```

## 5. Internal Dependencies
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- [`slabflux/core/spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
