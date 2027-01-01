# SlabFlux Sys: Hardware Telemetry ([`hardware_telemetry.hpp`](../../../include/slabflux/sys/hardware_telemetry.hpp), [`lbr_analyzer.hpp`](../../../include/slabflux/sys/lbr_analyzer.hpp))

## Background & Purpose

- **Why It Exists (The Problem):** Standard profiling tools and OS-mediated `read(2)` calls on `perf` file descriptors incur user-kernel context switches (hundreds to thousands of nanoseconds) and introduce severe observer effects that distort nanosecond-scale latency measurements on the hot path.
- **What It Is For & Where It Fits:** `hardware_telemetry.hpp` provides sub-35-cycle, zero-syscall hardware Performance Monitoring Unit (PMU) counter reads in user space, either via direct `rdpmc` sampling (`pmu<Event>::sample()`) or via a `perf_event_open` control page mapped into user space and read through a lock-free seqlock (`pmu_monitor`). Alongside `lbr_analyzer.hpp`, it serves as the low-overhead instrumentation layer for compute and clock subsystems (such as `clock_node` telemetry). Engineers should use `pmu` or `pmu_monitor` whenever measuring CPU cycles, cache misses, or branch events inside latency-critical loops.

## 1. Architectural Overview
Namespace: `slabflux::sys`

In nanosecond-scale engineering, software profilers (such as `perf` or `gprof`) introduce observer effects that distort the latency being measured. `hardware_telemetry.hpp` interfaces directly with CPU Performance Monitoring Units (PMUs) via `rdpmc` and Linux `perf_event_open` mapped control pages to achieve sub-35-cycle user-space counter reads without crossing the kernel boundary on the hot path.

A companion module, `lbr_analyzer` (`lbr_analyzer.hpp`), complements PMU counters by capturing hardware Last Branch Record (LBR) execution traces.

## 2. Data Structures, Memory Layout & Alignment
### `struct pmu_event`
Compile-time event descriptor:
- `static constexpr uint32_t FIXED_FUNCTION_MASK = (1U << 30);` — Bitmask selecting Intel fixed-function counters.
- `uint32_t counter_idx;` — Hardware PMC index passed in `ECX` to `rdpmc`.
- `consteval pmu_event(uint32_t idx)` — Compile-time-only constructor.

### `inline constexpr pmu_event PMU_CYCLES{pmu_event::FIXED_FUNCTION_MASK + 0};`
Predefined fixed-function cycle counter event.

### `template <pmu_event Event> class pmu`
Stateless template reader parameterized by a `consteval pmu_event` non-type template parameter.

### `class pmu_monitor`
Manages kernel-initialized `perf_event_open` counters with user-space `mmap` fast-path reading:
- `int fd_{-1};` — `perf_event_open` file descriptor.
- `perf_event_mmap_page* pc_{nullptr};` — Memory-mapped `perf_event_mmap_page` control page.

## 3. Algorithms, Concurrency & Invariants
### Direct `rdpmc` Sampling (`pmu<Event>::sample`)
Injects `Event.counter_idx` as a compile-time constant into `ECX` and executes `asm volatile("rdpmc" : "=a"(low), "=d"(high) : "c"(Event.counter_idx) : "memory")`, returning `(static_cast<uint64_t>(high) << 32) | low`.

### Kernel Setup & Seqlock Fast-Path (`pmu_monitor`)
1. `open_counter(uint32_t type, uint64_t config)`:
   - Populates `perf_event_attr` with `disabled = 1`, `exclude_kernel = 1`, `exclude_hv = 1`.
   - Calls `syscall(__NR_perf_event_open, &pe, 0, -1, -1, 0)` (current thread, any CPU).
   - If `fd_ != -1`, maps one page (`sysconf(_SC_PAGESIZE)`) with `PROT_READ, MAP_SHARED` into `pc_` and enables the counter via `ioctl(fd_, PERF_EVENT_IOC_ENABLE, 0)`.
2. `read_counter()`:
   - Returns `0` immediately if `!pc_` (`SL_EXPECT_FALSE`).
   - Executes a lock-free seqlock loop over `pc_->lock`: reads `seq = pc_->lock`, `index = pc_->index`, `count = pc_->offset`; if `index > 0` (`SL_EXPECT_TRUE`), executes `rdpmc` with `ecx = index - 1` and adds `(static_cast<uint64_t>(d) << 32) | a` to `count`; repeats while `pc_->lock != seq` using compiler memory barriers (`asm volatile("" ::: "memory")`).
3. `~pmu_monitor()`: Unmaps `pc_` (if non-null and `!= MAP_FAILED`) and closes `fd_` (if `!= -1`).

## 4. Public API & Signatures
```cpp
namespace slabflux::sys {
    struct pmu_event {
        static constexpr uint32_t FIXED_FUNCTION_MASK = (1U << 30);
        uint32_t counter_idx;
        consteval pmu_event(uint32_t idx);
    };

    inline constexpr pmu_event PMU_CYCLES{pmu_event::FIXED_FUNCTION_MASK + 0};

    template <pmu_event Event>
    class pmu {
    public:
        SLAB_FORCE_INLINE uint64_t sample() const noexcept;
    };

    class pmu_monitor {
    public:
        void open_counter(uint32_t type, uint64_t config);
        SLAB_FORCE_INLINE uint64_t read_counter() const noexcept;
        ~pmu_monitor();
    };
}
```
- `pmu<Event>::sample() const noexcept` — Reads the hardware PMC specified by `Event.counter_idx` via `rdpmc`.
- `pmu_monitor::open_counter(uint32_t type, uint64_t config)` — Opens and enables a `perf_event_open` counter and maps its user-space control page.
- `pmu_monitor::read_counter() const noexcept` — Reads the mapped PMC via seqlock-protected `rdpmc`, returning `0` if unmapped.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
