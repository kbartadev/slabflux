# Blueprint: Hardware Topology & Alignment Overrides Architecture

## 1. Architectural Role
These two headers form the foundation for deterministic execution layout: `hot_path_alignment.hpp` controls compiler code-generation, section placement, and branch/loop hints for the hot path, while `hardware_topology.hpp` binds execution threads and HugePage memory allocations to specific CPU cores and local NUMA nodes.

## 2. Core Components & API Quick-Reference
- **[`hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)**:
  - **Compiler & Section Macros**:
    - `SLAB_FORCE_INLINE` (`__attribute__((flatten, always_inline)) inline` on GCC/Clang; `__forceinline` on MSVC).
    - `SLAB_HOT` (`__attribute__((hot))` + `SLAB_FORCE_INLINE`), `SLAB_COLD` (`__attribute__((cold, noinline))`), `SLAB_RESTRICT`.
    - `SL_ALIGN` (`alignas(64)`), `SL_SECTION_HOT` (`section(".text.hot")`), `SLAB_EXPERT_HOT(name)` (`.text.expert.<name>`, 64-byte aligned).
    - `SLAB_FLAT_PATH` (Clang loop unroll full, vectorize/interleave disabled), `SL_LIKELY`/`SL_UNLIKELY`, `SL_EXPECT_TRUE`/`SL_EXPECT_FALSE`, `SLAB_IOPRIO_RT`, `SLAB_HARDWARE_HALT()` (`__builtin_trap()` on Linux, `__debugbreak()` on MSVC).
  - **Utilities & Concepts**:
    - `slabflux::hw::has_hugepage_support()` — Reads `/proc/sys/vm/nr_hugepages`.
    - `slabflux::core::POD<T>` — `std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T>`.
    - `slab_anchor_assert(T* ptr)`, `critical_path_step(engine, ingress, journal)`, `handle_critical_error(const char* msg)` (`SLAB_COLD`, logs and calls `std::abort()`).
- **[`hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp)** (`struct hardware_topology`, `namespace slabflux::core`):
  - `static int get_current_cpu() noexcept` — `sched_getcpu()` on Linux; `GetCurrentProcessorNumber()` on Windows.
  - `static void pin_thread(uint32_t cpu_id)` — Pins via `pthread_setaffinity_np` and requests `SCHED_FIFO` priority 99 on Linux (throws `std::system_error` on affinity failure; warns once if `SCHED_FIFO` fails).
  - `static bool verify_l2_isolation(int cpu1, int cpu2) noexcept` — Checks `/sys/devices/system/cpu/cpu*/cache/index2/shared_cpus_list`.
  - `static bool verify_l1i_isolation(int cpu1, int cpu2) noexcept` — Checks `/sys/devices/system/cpu/cpu*/topology/thread_siblings_list`.
  - `static void bind_memory_to_local_numa(void* ptr, size_t size)` — Calls `mbind(..., MPOL_BIND, ..., MPOL_MF_STRICT)` on multi-node systems.
  - `static void* allocate_on_local_node(size_t size, size_t alignment = 2 * 1024 * 1024)` / `deallocate_on_local_node(void* ptr, size_t size)` — Allocates 2MB HugePages with `MAP_POPULATE | MAP_LOCKED` (with fallbacks) and binds to local NUMA node.
  - `template<typename T, size_t Capacity> static T* allocate_huge_pinned(int numa_node)` — Allocates 2MB-aligned pinned HugePages (with fallbacks and `MADV_HUGEPAGE`).

## 3. Integration & Constraints
- **Dependencies**: `hot_path_alignment.hpp` includes `slabflux/hw/intrinsics.hpp` and `slabflux/core/physical_layout.hpp`; `hardware_topology.hpp` includes `slabflux/platform/os.hpp` and `libnuma` (`numa.h`, `numaif.h`) on non-Windows platforms.
- **Headers**: [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), [`include/slabflux/core/hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp).
