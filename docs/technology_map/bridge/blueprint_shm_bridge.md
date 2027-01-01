# Blueprint: shm_bridge.hpp

**Header:** [`include/slabflux/bridge/shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp)

## 1. Architectural Role
`shm_bridge` provides a zero-allocation, cross-process shared-memory transport wrapper around `slabflux::core::spsc_ring_conduit`. It maps a named POSIX shared memory segment (or Windows file mapping) into the caller's virtual address space, pre-faults and pins pages when permitted, and exposes direct reference access to the underlying lock-free ring without pointer indirection.

## 2. Core Components & API Quick-Reference
- **`slabflux::io::ipc_role`** (`enum class ipc_role : uint8_t`):
  - `creator` — Unlinks any stale segment, creates and truncates the shared memory object, and placement-constructs `spsc_ring_conduit<EventType, Capacity>` in the mapped region.
  - `joiner` — Opens and maps an existing shared memory segment created by the peer process.
- **`slabflux::bridge::shm_bridge<EventType, Capacity>`** (`alignas(64)`, non-copyable):
  - `explicit shm_bridge(const std::string& name, io::ipc_role role)` — Validates non-empty `name` (throws `std::invalid_argument`), copies up to 255 characters into `char shm_name_[256]`, rounds `sizeof(spsc_ring_conduit<EventType, Capacity>)` up to `PAGE_SIZE` (`4096`), opens/maps the segment, and initializes the conduit when `role == io::ipc_role::creator`.
  - `~shm_bridge() noexcept` — On `creator`, explicitly invokes `wire().~spsc_ring_conduit()` and `::shm_unlink(shm_name_)` (POSIX); unmaps memory and closes descriptors/handles.
  - `[[nodiscard]] SLAB_FORCE_INLINE slabflux::core::spsc_ring_conduit<EventType, Capacity>& wire() noexcept` — Returns a direct reference to the mapped `spsc_ring_conduit<EventType, Capacity>`.
  - `[[nodiscard]] SLAB_FORCE_INLINE uint8_t get_error_state() const noexcept` — Returns `error_state_` (0 on POSIX/success; 5 or 6 on Windows mapping failures).

## 3. Integration & Constraints
- **Capacity**: `Capacity` is forwarded to `slabflux::core::spsc_ring_conduit<EventType, Capacity>` and must be a power of two.
- **POSIX Mapping & Pinning**: Maps with `MAP_SHARED | MAP_POPULATE | MAP_LOCKED`, automatically falling back to `MAP_SHARED | MAP_POPULATE` if `MAP_LOCKED` fails due to `ulimit -l` / privilege limits. Throws `std::runtime_error` if `shm_open`, `ftruncate`, or `mmap` fails.
- **Lifecycle Ordering**: The `creator` process must construct `shm_bridge` before any `joiner` process opens the segment, and the `creator` destructor unlinks the `/dev/shm` name on exit.
- **Header & Related Docs**:
  - Header: [`include/slabflux/bridge/shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp)
  - Component & Foundation: [`shm_bridge.md`](shm_bridge.md), [`shm_bridge_foundation.md`](shm_bridge_foundation.md), [`blueprint_spsc_ring_conduit.md`](../core/blueprint_spsc_ring_conduit.md)
