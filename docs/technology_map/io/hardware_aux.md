# SlabFlux I/O: Hardware Auxiliary (`slabflux/io/hardware_aux.hpp`)

> **Header status:** No `slabflux/io/hardware_aux.hpp` header is currently present in `include/`; see [`slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp), [`slabflux/core/hardware_barrier.hpp`](../../../include/slabflux/core/hardware_barrier.hpp), and [`slabflux/io/hardware_shaper.hpp`](../../../include/slabflux/io/hardware_shaper.hpp).

## 1. Architectural Overview
Default OS thread scheduling and memory allocation allow hot-path threads to migrate across cores and NUMA nodes, share L1i/L2 caches with noisy neighbors or SMT siblings, and suffer 4 KiB page-fault and TLB-miss jitter on first touch. `slabflux::core::hardware_topology` (documented here under `io/hardware_aux.md` while implemented in [`slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp)) provides the privileged OS-bypass bootstrap primitives for core pinning (`pin_thread`), L1i/L2 cache-slice isolation auditing, HugePage/pinned allocation, and local NUMA memory binding (`mbind`). Engine initialization invokes these primitives before launching network pollers or SPSC conduits so hot-path threads and slab pools remain NUMA-local and cache-isolated, preventing cross-socket latency and scheduler-induced jitter.

- **Execution & Platform Model**: Cross-platform static utility struct (`hardware_topology`) supporting Linux (via `pthread_setaffinity_np`, `pthread_setschedparam`, `libnuma`, `mbind`, `mmap`, and `/sys/devices/system/cpu/` sysfs queries) and Windows (via `SetThreadAffinityMask`, `SetThreadPriority`, `VirtualAlloc`, and `VirtualFree`).
- **Concurrency Model**: Stateless static helper methods. Thread-safe for concurrent initialization calls; `pin_thread` uses a process-wide `static std::atomic<bool> warned{false}` flag to emit at most one diagnostic warning if `SCHED_FIFO` elevation fails.

## 2. Data Structures, Memory Layout & Alignment
- **`struct hardware_topology`**: Stateless utility struct containing only `static` member functions (no instance fields or alignment specifiers).
- **Page & Alignment Constants**:
  - Default HugePage alignment in `allocate_on_local_node`: `2 * 1024 * 1024` bytes (2 MiB).
  - `deallocate_on_local_node` and `allocate_huge_pinned<T, Capacity>` align sizes up to 2 MiB (`2 * 1024 * 1024`) boundaries.
  - Windows manual pre-faulting steps in `4096`-byte (4 KiB) increments.

## 3. Algorithms, Concurrency & Invariants
- **Core Pinning & Real-Time Scheduling (`pin_thread`)**:
  - **Linux**: Computes `target_cpu = cpu_id % (num_cores ? num_cores : 1)` using `sysconf(_SC_NPROCESSORS_ONLN)`, binds the calling thread with `pthread_setaffinity_np`, and throws `std::system_error(ret, std::generic_category(), ...)` on failure. Attempts to set `SCHED_FIFO` with `sched_priority = 99` via `pthread_setschedparam`; failure is non-fatal and logs a single warning to `std::cerr` guarded by `warned.exchange(true)`.
  - **Windows**: Queries `GetProcessAffinityMask`, computes `target_cpu = cpu_id % (num_cores ? num_cores : 1)` using `__builtin_popcountll(system_mask)`, binds with `SetThreadAffinityMask`, throws `std::system_error(GetLastError(), std::system_category(), ...)` on failure, and sets `THREAD_PRIORITY_TIME_CRITICAL`.
- **Cache-Slice Isolation Audits**:
  - `verify_l2_isolation(int cpu1, int cpu2)`: Returns `false` if either ID is negative or `cpu1 == cpu2`. On Linux, reads `/sys/devices/system/cpu/cpu<N>/cache/index2/shared_cpus_list` via `open`/`read`/`close` and returns `list1 != list2` (different strings indicate separate physical L2 cache slices). Non-Linux platforms return `true`.
  - `verify_l1i_isolation(int cpu1, int cpu2)`: Returns `false` if either ID is negative or `cpu1 == cpu2`. On Linux, reads `/sys/devices/system/cpu/cpu<N>/topology/thread_siblings_list`. Returns `true` if either list is empty; otherwise returns `list1 != list2` (detecting SMT siblings sharing L1i/L1d). Non-Linux platforms return `true`.
- **NUMA Binding (`bind_memory_to_local_numa`)**:
  - On Linux, returns early if `numa_available() < 0` or `numa_num_configured_nodes() <= 1`. Determines the calling thread's current CPU (`sched_getcpu()`) and NUMA node (`numa_node_of_cpu(cpu)`, clamping negative to `0`), then calls `mbind(ptr, size, MPOL_BIND, &nodemask, numa_num_configured_nodes(), MPOL_MF_STRICT)`. Throws `std::system_error(errno, std::generic_category(), ...)` on failure. No-op on Windows.
- **HugePage & Pinned Allocation**:
  - `allocate_on_local_node`: Returns `nullptr` if `size == 0`. Aligns size to `alignment` (default 2 MiB).
    - **Linux 3-tier fallback**: (1) `MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_POPULATE | MAP_LOCKED` (plus `MAP_HUGE_2MB` if defined); (2) standard pages with `MAP_POPULATE | MAP_LOCKED`; (3) standard pages with `MAP_POPULATE` only. On success, calls `bind_memory_to_local_numa(ptr, aligned_size)`. Returns `nullptr` if all `mmap` attempts fail.
    - **Windows**: Attempts `VirtualAlloc` with `MEM_LARGE_PAGES`, falls back to standard `MEM_COMMIT | MEM_RESERVE`, and manually touches every 4 KiB page (`volatile char*`) to pre-fault memory.
  - `allocate_huge_pinned<T, Capacity>(int numa_node)`:
    - **Linux 3-tier fallback**: (1) `MAP_HUGETLB | MAP_LOCKED`; (2) `MAP_LOCKED` + `::madvise(ptr, size, MADV_HUGEPAGE)`; (3) `MAP_PRIVATE | MAP_ANONYMOUS` (throws `std::system_error` if exhausted). If `numa_node != -1` and multi-node NUMA is available, calls `numa_set_preferred(numa_node)`.
    - **Windows**: Allocates `Capacity * sizeof(T)` via `VirtualAlloc(..., MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)`.

## 4. Public API & Signatures
All functions are `static` members of `slabflux::core::hardware_topology`:
- `static int get_current_cpu() noexcept` — Returns `sched_getcpu()` on POSIX or `GetCurrentProcessorNumber()` on Windows.
- `static void pin_thread(uint32_t cpu_id)` — Pins the calling thread to `cpu_id % num_cores` and elevates scheduling priority. Throws `std::system_error` if affinity assignment fails.
- `static bool verify_l2_isolation(int cpu1, int cpu2) noexcept` — Checks whether `cpu1` and `cpu2` have distinct L2 cache `shared_cpus_list` entries.
- `static bool verify_l1i_isolation(int cpu1, int cpu2) noexcept` — Checks whether `cpu1` and `cpu2` have distinct `thread_siblings_list` entries.
- `static void bind_memory_to_local_numa(void* ptr, size_t size)` — Binds `[ptr, ptr + size)` to the caller's current NUMA node via `mbind(..., MPOL_BIND, ..., MPOL_MF_STRICT)`. Throws `std::system_error` on failure.
- `static void* allocate_on_local_node(size_t size, size_t alignment = 2 * 1024 * 1024)` — Allocates aligned, pre-faulted, NUMA-bound memory with HugePage preference and graceful fallbacks.
- `static void deallocate_on_local_node(void* ptr, size_t size) noexcept` — Releases memory allocated by `allocate_on_local_node` (`munmap` on POSIX with 2 MiB size rounding; `VirtualFree(..., MEM_RELEASE)` on Windows).
- `template<typename T, size_t Capacity> static T* allocate_huge_pinned(int numa_node)` — Allocates a pinned 2 MiB-aligned array of `Capacity` elements of `T` with HugePage/THP fallback and optional `numa_set_preferred(numa_node)`. Throws `std::system_error` on total exhaustion (POSIX).

## 5. Internal Dependencies
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
