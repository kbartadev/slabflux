# SlabFlux Sys: Cache Partitioner ([`cache_partitioner.hpp`](../../../include/slabflux/sys/cache_partitioner.hpp))

## Background & Purpose
- **Why It Exists:** On multi-core CPUs, the Last Level Cache (L3) is shared across all cores, so OS interrupts, background daemons, and non-critical threads can evict hot working sets (such as model weights, order books, or lock-free conduits) and cause severe tail-latency spikes.
- **What It Is For & Where It Fits:** `cache_partitioner` wraps the Linux `resctrl` interface (`/sys/fs/resctrl`) to configure Intel Cache Allocation Technology (CAT) Capacity Bitmasks and bind the process PID to an isolated Class of Service without heap allocation. During runtime initialization in `rte::environment`, `cache_partitioner::enforce_exclusive_l3` partitions L3 ways between `"sovereign_expert"` and `"sovereign_control"` groups. Use it at startup to isolate latency-critical compute and control paths from noisy-neighbor cache eviction.

## 1. Architectural Overview
Namespace: `slabflux::sys`

In modern multi-core processors, the Last Level Cache (L3 Cache) is shared across all cores. Background tasks, SSH sessions, and OS interrupts constantly fetch unrelated data into the L3 cache, evicting critical memory blocks (such as Order Books or Conduits) required by the trading engine.

`cache_partitioner` establishes hardware-level cache boundaries via Intel CAT (Cache Allocation Technology) exposed through the Linux `resctrl` (Resource Control) filesystem (`/sys/fs/resctrl`). It binds the current process to an isolated `resctrl` Class of Service (CLOS) with a dedicated Capacity Bitmask (CBM), preventing noisy neighbors from evicting the SlabFlux hot path.

## 2. Data Structures, Memory Layout & Alignment
### `class cache_partitioner`
Stateless utility class containing:
- `struct scoped_fd` (private RAII file descriptor guard):
  - `int fd;` — Wrapped POSIX file descriptor.
  - Automatically closes `fd` in `~scoped_fd() noexcept` when `fd >= 0`.
  - Provides implicit conversion `operator int() const noexcept` and `bool is_valid() const noexcept`.

All path and payload formatting uses fixed-size stack buffers (`char path[256]`, `char payload[64]`) to avoid heap allocations.

## 3. Algorithms, Concurrency & Invariants
### Intel RDT / `resctrl` Enforcement
`enforce_exclusive_l3(const std::string& group_name, uint32_t intensity)` performs the following sequence:
1. **Support Check**: Calls `is_supported()`, which checks `access("/sys/fs/resctrl", F_OK) == 0`. If `resctrl` is unavailable, the function returns immediately without error.
2. **Capacity Bitmask Computation**: Clamps `intensity` to `[2, 20]` (`std::max(2u, std::min(intensity, 20u))`) and constructs a contiguous bitmask `uint32_t mask = (1 << ways) - 1`.
3. **Schemata Submission**: Formats `/sys/fs/resctrl/<group_name>/schemata` into a 256-byte stack buffer, opens it with `O_WRONLY | O_CLOEXEC`, and writes `"L3:0=%x\n"` formatted with `mask`.
4. **PID Binding**: Formats `/sys/fs/resctrl/<group_name>/tasks`, opens it with `O_WRONLY | O_CLOEXEC`, and writes `"%d\n"` with `::getpid()` to assign the current process to the `resctrl` group.

### Error Handling
- File open/write failures are handled silently (`is_valid()` check; `[[maybe_unused]]` on `::write` return value), allowing graceful degradation when running without `resctrl` privileges or on unsupported CPUs.

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {
    class cache_partitioner {
    public:
        static bool is_supported() noexcept;
        static void enforce_exclusive_l3(const std::string& group_name, uint32_t intensity);
    };
}
```
- `is_supported() noexcept` — Returns `true` if `/sys/fs/resctrl` exists and is accessible.
- `enforce_exclusive_l3(const std::string& group_name, uint32_t intensity)` — Configures the L3 cache bitmask (`2..20` ways) for `group_name` and binds the current process PID to that `resctrl` group.
