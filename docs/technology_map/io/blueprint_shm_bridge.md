# Blueprint: shm_bridge.hpp

**Header:** [`include/slabflux/bridge/shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp)

## 1. Architectural Role
`shm_bridge` provides a zero-allocation, cross-process shared-memory interconnect in `namespace slabflux::bridge`. It maps a page-aligned POSIX shared-memory object (or Windows file mapping) into virtual memory and overlays a `slabflux::core::spsc_ring_conduit<EventType, Capacity>` directly onto the mapped region, enabling single-cycle, zero-indirection IPC between producer and consumer processes.

## 2. Core Components & API Quick-Reference

- **Enum `slabflux::io::ipc_role : uint8_t`**:
  - `creator`: unlinks any existing POSIX segment, creates and truncates the shared-memory region, placement-new constructs `spsc_ring_conduit<EventType, Capacity>`, and destroys/unlinks it on teardown.
  - `joiner`: opens and maps the existing shared-memory region without re-initializing or unlinking it.
- **Class `alignas(64) slabflux::bridge::shm_bridge<EventType, Capacity>`** (non-copyable):
  - **Constructor**: `explicit shm_bridge(const std::string& name, io::ipc_role role)`
    - Validates `!name.empty()` (throws `std::invalid_argument`).
    - Rounds `sizeof(slabflux::core::spsc_ring_conduit<EventType, Capacity>)` up to a `4096`-byte `PAGE_SIZE` boundary.
    - **POSIX (`!_WIN32`)**: uses `::shm_open` (`O_CREAT | O_RDWR | O_EXCL` with `0666` for `creator`, `O_RDWR` for `joiner`), `::ftruncate` for `creator`, and `::mmap(..., PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE | MAP_LOCKED, ...)` with fallback to `MAP_SHARED | MAP_POPULATE`. Throws `std::runtime_error` on failure.
    - **Windows (`_WIN32`)**: uses `CreateFileMappingA` / `OpenFileMappingA` and `MapViewOfFile`, recording `error_state_` (`5` or `6`) on failure.
    - On `creator`, placement-news `spsc_ring_conduit<EventType, Capacity>` at `mapped_mem_`.
  - **Destructor**: `~shm_bridge() noexcept` — if `creator`, explicitly invokes `wire().~spsc_ring_conduit()` before unmapping, closing, and (on POSIX `creator`) calling `::shm_unlink`.
  - **`[[nodiscard]] SLAB_FORCE_INLINE uint8_t get_error_state() const noexcept`**: returns `error_state_` (`0` on success).
  - **`[[nodiscard]] SLAB_FORCE_INLINE slabflux::core::spsc_ring_conduit<EventType, Capacity>& wire() noexcept`**: returns a direct reference to `*reinterpret_cast<spsc_ring_conduit<EventType, Capacity>*>(mapped_mem_)`.

## 3. Integration & Constraints
- **Capacity Requirement**: `Capacity` is passed directly to `spsc_ring_conduit<EventType, Capacity>` and must be a power of two.
- **Name Length**: `shm_name_` is a fixed 256-byte buffer (`char shm_name_[256]`) to avoid heap tracking overhead; names longer than 255 characters are truncated.
- **Page Locking & Privileges**: `MAP_LOCKED` pins pages into physical RAM to avoid swap transitions; if `ulimit -l` restricts memory locking, the constructor falls back to `MAP_SHARED | MAP_POPULATE` without failing.
- **Header & Dependencies**: [`include/slabflux/bridge/shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp), [`include/slabflux/core/spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp), [`include/slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp), [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp).
