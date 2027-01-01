# Blueprint: Hardware Topology Architecture

## 1. Architectural Role
The topology subsystem aligns software data structures, instruction placement, thread scheduling, and NUMA memory allocation to physical CPU cache and socket boundaries, eliminating false sharing, cross-socket memory traffic, and instruction-cache thrashing on the hot path.

## 2. Core Components & API Quick-Reference
- **Cache-Line Isolation & Layout Verification**:
  - [`cache_shield.hpp`](../../../include/slabflux/core/cache_shield.hpp): `concept ArchitectureAligned<T, Align = 64>` and `template<typename T, size_t CacheLineSize = 64> struct alignas(CacheLineSize) cache_shield` (pads `T` to an exact multiple of `CacheLineSize`).
  - [`alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp): `struct layout_verifier` with `consteval` checks `enforce_cache_aligned<Offset>()`, `enforce_isolation<Offset1, Offset2>()`, and `enforce_offset<ActualOffset, ExpectedOffset>()`, plus bridge macros `SLAB_ENFORCE_OFFSET`, `SLAB_ENFORCE_CACHE_ALIGNED`, and `SLAB_ENFORCE_ISOLATION`.
- **NUMA Locality, Thread Pinning & Cache Isolation Audits**:
  - [`hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp): `struct hardware_topology` with `get_current_cpu()`, `pin_thread(uint32_t cpu_id)` (Linux `pthread_setaffinity_np` + `SCHED_FIFO` priority 99; Windows `SetThreadAffinityMask` + `THREAD_PRIORITY_TIME_CRITICAL`), `verify_l2_isolation(int cpu1, int cpu2)`, `verify_l1i_isolation(int cpu1, int cpu2)`, `bind_memory_to_local_numa(void* ptr, size_t size)` (`mbind` with `MPOL_BIND`), `allocate_on_local_node(size_t size, size_t alignment = 2MB)`, `deallocate_on_local_node(void* ptr, size_t size)`, and `allocate_huge_pinned<T, Capacity>(int numa_node)`.
  - [`memory_topology.hpp`](../../../include/slabflux/core/memory_topology.hpp): `concept MemoryTopologyPolicy<T>` (`allocate`, `deallocate`, `lock`, `unlock`, `advise`) and `DefaultLinuxMemoryTopology` / `DefaultMemoryTopology` (`mmap` with `MAP_HUGETLB | MAP_HUGE_2MB | MAP_POPULATE | MAP_LOCKED` and fallbacks, `mlock`, `madvise(MADV_HUGEPAGE | MADV_DONTDUMP)`).
- **I-Cache Pinning & Hot/Cold Separation**:
  - [`hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp): Defines `SLAB_FORCE_INLINE`, `SLAB_HOT`, `SLAB_COLD`, `SLAB_RESTRICT`, `SL_ALIGN` (`alignas(64)`), `SL_SECTION_HOT` (`.text.hot`), `SLAB_EXPERT_HOT(name)`, `SLAB_FLAT_PATH`, `SL_LIKELY`/`SL_UNLIKELY`, `SLAB_IOPRIO_RT`, `SLAB_HARDWARE_HALT()` (`__builtin_trap()`), `slabflux::hw::has_hugepage_support()`, `concept POD<T>`, `slab_anchor_assert()`, `critical_path_step()`, and `handle_critical_error()`.
  - [`instruction_shield.hpp`](../../../include/slabflux/core/instruction_shield.hpp): Defines `SLAB_HOT_SECTION`, `SLAB_ALIGN_CODE`, and `process_trade_event_inline()`.
- **Memory Integrity & Telemetry**:
  - [`integrity_validator.hpp`](../../../include/slabflux/core/integrity_validator.hpp): `integrity_validator::compute_crc32c`, `compute_checksum`, `verify_or_panic` (SSE4.2 `_mm_crc32_u64`).
  - [`integrity_guard.hpp`](../../../include/slabflux/core/integrity_guard.hpp): `integrity_wrapper<T>` (`0xCAFEBABECAFEBABE` / `0xDEADBEEFDEADBEEF` canaries), `poison_block()` (`0xA5` under `SLAB_DEBUG`), `verify_canary()`.
  - [`nanoscope_bridge.hpp`](../../../include/slabflux/bridge/nanoscope_bridge.hpp): Lock-free 4096-entry `telemetry_event` ring using `__rdtsc()`.
  - [`chip_telemetry.hpp`](../../../include/slabflux/core/chip_telemetry.hpp): `msr_reader<msr_event>` (`rdmsr` for `MSR_TSC`, `MSR_APERF`, `MSR_MPERF`) and `alignas(64) chip_telemetry`.

## 3. Integration & Constraints
- **Platform Requirements**: Linux NUMA/HugePage features require `libnuma` (`numa.h`, `numaif.h`) and appropriate `ulimit -l` / HugePage sysctl configuration; `SCHED_FIFO` requires `CAP_SYS_NICE` or root.
- **Headers**: [`cache_shield.hpp`](../../../include/slabflux/core/cache_shield.hpp), [`alignment_checks.hpp`](../../../include/slabflux/core/alignment_checks.hpp), [`hardware_topology.hpp`](../../../include/slabflux/core/hardware_topology.hpp), [`memory_topology.hpp`](../../../include/slabflux/core/memory_topology.hpp), [`hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), [`instruction_shield.hpp`](../../../include/slabflux/core/instruction_shield.hpp), [`integrity_validator.hpp`](../../../include/slabflux/core/integrity_validator.hpp), [`integrity_guard.hpp`](../../../include/slabflux/core/integrity_guard.hpp), [`nanoscope_bridge.hpp`](../../../include/slabflux/bridge/nanoscope_bridge.hpp), [`chip_telemetry.hpp`](../../../include/slabflux/core/chip_telemetry.hpp).
