# SlabFlux Bridge: IPC Shared Memory Bridge ([`shm_bridge.hpp`](../../../include/slabflux/bridge/shm_bridge.hpp), [`shm_arena_duplex.hpp`](../../../include/slabflux/io/shm_arena_duplex.hpp))

## 1. Architectural Overview
Namespaces: `slabflux::io` (`ipc_role`), `slabflux::bridge` (`shm_bridge`)

Standard IPC channels such as Unix domain sockets or pipes require kernel syscalls and data copies per message, while naive `mmap` wrappers suffer from page-fault jitter on first touch, swap-out latency, and pointer indirection or `std::string` heap allocations.

`shm_bridge.hpp` is the foundational cross-process shared-memory transport in `slabflux::bridge`, providing ultra-low latency, zero-copy, lock-free Inter-Process Communication (IPC). It wraps a wait-free `slabflux::core::spsc_ring_conduit<EventType, Capacity>` directly inside a page-aligned POSIX `/dev/shm` segment (mapped with `MAP_POPULATE | MAP_LOCKED` when permitted) on Linux/Unix or a named file mapping on Windows. Upstream I/O endpoints `io::shm_ingress` and `io::shm_egress` compose `shm_bridge` to expose zero-copy, lock-free inter-process event rings via `wire()`.

*(Note: `shm_arena_duplex.hpp` is a companion header in `slabflux/io/` providing ASLR relative-offset translation and non-temporal streaming for linked/small payloads; this document details the exact layout and contract of `shm_bridge.hpp`.)*

## 2. Data Structures, Memory Layout & Alignment

### `enum class slabflux::io::ipc_role : uint8_t`
- `creator` — Unlinks any prior segment, creates and sizes the shared memory object, placement-constructs the `spsc_ring_conduit`, and destroys/unlinks it on teardown.
- `joiner` — Opens and maps an existing shared memory segment without re-constructing or unlinking it.

### `template <typename EventType, size_t Capacity> class alignas(64) slabflux::bridge::shm_bridge`
- **Constants:** `static constexpr std::size_t PAGE_SIZE = 4096;`
- **Members:**
  - `std::size_t total_size_{0}` — `sizeof(slabflux::core::spsc_ring_conduit<EventType, Capacity>)` rounded up to a 4096-byte page boundary via `(total_size_ + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1)`.
  - `void* mapped_mem_{nullptr}` — Base address of the mapped shared memory region.
  - `io::ipc_role role_` — Process role (`creator` or `joiner`).
  - `uint8_t error_state_{0}` — Branchless error code (`0` on success; `5` or `6` on Windows mapping failures).
  - `char shm_name_[256]{0}` — Fixed-size name buffer eliminating `std::string` heap tracking overhead.
  - Platform handle: `int shm_fd_{-1}` (POSIX) or `HANDLE hMapFile_{nullptr}` (Windows).
- **Copy Semantics:** Non-copyable (`shm_bridge(const shm_bridge&) = delete`, copy assignment deleted).

## 3. Algorithms, Concurrency & Invariants
- **POSIX Initialization (`!_WIN32`):**
  1. Throws `std::invalid_argument` if `name.empty()`.
  2. `creator` calls `::shm_unlink(shm_name_)` then `::shm_open(shm_name_, O_CREAT | O_RDWR | O_EXCL, 0666)` and `::ftruncate(shm_fd_, static_cast<off_t>(total_size_))`. `joiner` calls `::shm_open(shm_name_, O_RDWR, 0666)`. Throws `std::runtime_error` on `shm_open` or `ftruncate` failure.
  3. Maps with `::mmap(nullptr, total_size_, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_POPULATE | MAP_LOCKED, shm_fd_, 0)` to pre-fault pages and pin them in physical RAM. If `MAP_FAILED`, falls back to `MAP_SHARED | MAP_POPULATE` (for restricted `ulimit -l` environments); throws `std::runtime_error` if mapping still fails.
- **Windows Initialization (`_WIN32`):**
  - Uses `CreateFileMappingA` / `OpenFileMappingA` (sets `error_state_ = 5` and returns on failure) and `MapViewOfFile` (sets `error_state_ = 6`, closes handle, and returns on failure).
- **Placement Lifecycle:**
  - `creator` constructs the conduit in-place via `new (mapped_mem_) slabflux::core::spsc_ring_conduit<EventType, Capacity>()`.
  - On destruction (`~shm_bridge() noexcept`), if `mapped_mem_` is valid (`!= nullptr && != MAP_FAILED`), `creator` explicitly calls `wire().~spsc_ring_conduit()`, unmaps the region (`::munmap` / `::UnmapViewOfFile`), closes the descriptor/handle, and (`creator` on POSIX) calls `::shm_unlink(shm_name_)`.
- **Zero-Indirection Access (`wire()`):**
  - Overlays `slabflux::core::spsc_ring_conduit<EventType, Capacity>&` directly onto `mapped_mem_` via `reinterpret_cast`, eliminating member pointer indirection.

## 4. Public API & Signatures
```cpp
namespace slabflux::io {
    enum class ipc_role : uint8_t { creator, joiner };
}

namespace slabflux::bridge {

template <typename EventType, size_t Capacity>
class alignas(64) shm_bridge {
public:
    explicit shm_bridge(const std::string& name, io::ipc_role role);
    ~shm_bridge() noexcept;

    shm_bridge(const shm_bridge&) = delete;
    shm_bridge& operator=(const shm_bridge&) = delete;

    [[nodiscard]] SLAB_FORCE_INLINE uint8_t get_error_state() const noexcept;
    [[nodiscard]] SLAB_FORCE_INLINE slabflux::core::spsc_ring_conduit<EventType, Capacity>& wire() noexcept;
};

} // namespace slabflux::bridge
```
- `get_error_state() const noexcept`: Returns `error_state_` (`0` if healthy) without hot-path branches.
- `wire() noexcept`: Returns a direct reference to the shared `spsc_ring_conduit<EventType, Capacity>`.

## 5. Internal Dependencies
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- [`slabflux/core/spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
