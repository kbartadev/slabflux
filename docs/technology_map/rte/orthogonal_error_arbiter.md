# Orthogonal Error Arbiter ([`orthogonal_error_arbiter.hpp`](../../../include/slabflux/rte/orthogonal_error_arbiter.hpp))

## 1. Architectural Overview
Standard C++ exceptions (`try`/`catch`), `std::string` error messages, and mutex- or ring-buffer-backed error queues introduce heap allocations, stack unwinding overhead, lock contention, and backpressure or OOM failure modes when errors occur at high frequency on hot paths. Under bursty fault conditions (such as repeated network timeouts or corrupted frames), bounded queues fill up and either block producers or drop critical diagnostics, while enum and bitmask hierarchies require branching or bit-twiddling to classify.

In `slabflux::rte` (and nested `slabflux::rte::error_topology`), `orthogonal_error_arbiter` provides an exception-free, branchless, $O(1)$ **Orthogonal Subsumption Field** for error reporting and classification. It eliminates error queues, ring buffers, sequence versioning, enums, and bitmasks by encoding error hierarchies as prime-factorized Gödel numbers (`error_topology::code_t`) and mapping them onto a fixed-capacity, cache-line aligned (`alignas(64)`) array (`field_[Capacity]`, default `1024` entries = 8 KiB) of `std::atomic<uint64_t>` tensors with zero dynamic allocations. Hot-path producers emit errors wait-free via `record()` (`memory_order_release`), while out-of-band monitoring or control threads destructively harvest them via `try_harvest()` (`exchange(0, std::memory_order_acquire)`) without CAS loops, locks, or backpressure. Use `orthogonal_error_arbiter` whenever hot-path execution threads must report categorized faults without risking allocations, contention, or queue exhaustion.

## 2. Data Structures, Memory Layout & Alignment

### `namespace slabflux::rte::error_topology`
Prime-Factor Error Topology (Gödel Numbering):
- `using code_t = uint32_t;`
- **Base Dimensional Primes (`constexpr code_t`):**
  - `base_hardware = 2`
  - `base_network  = 3`
  - `base_compute  = 5`
  - `base_storage  = 7`
- **Compound Hierarchical Errors (`constexpr code_t`):**
  - `net_timeout   = base_network * 11` (`33`)
  - `net_corrupt   = base_network * 13` (`39`)
  - `hw_thermal    = base_hardware * 17` (`34`)
  - `hw_numa_fault = base_hardware * 19` (`38`)
  - `logic_nan     = base_compute * 23` (`115`)

### `template <size_t Capacity = 1024> class alignas(64) orthogonal_error_arbiter`
- **Compile-Time Constraint:**
  - `static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two for bitwise clipping.");`
- **Private Members:**
  - `alignas(64) std::atomic<uint64_t> field_[Capacity]` — Array of 64-bit error tensors packed as `[ 32-bit Gödel Error Code (bits 63..32) | 32-bit Magnitude/Severity (bits 31..0) ]`.
- **Copy Semantics:** Non-copyable (`orthogonal_error_arbiter(const orthogonal_error_arbiter&) = delete;`, `operator= = delete`).

## 3. Algorithms, Concurrency & Invariants
- **O(1) Hierarchy Check (`error_topology::is_a`):**
  - Computes `(error % category) == 0`. Because compound codes are products of base dimensional primes and unique prime factors, divisibility tests category membership in $O(1)$ without branches or bitmasks.
- **Coordinate Projection (`project_coordinate`):**
  - Uses Knuth's multiplicative hash: `(code * 2654435761U) & (Capacity - 1)` to map a `code_t` onto `[0, Capacity - 1]`.
- **Wait-Free Subsumption (`record`):**
  - Packs `tensor = (static_cast<uint64_t>(code) << 32) | magnitude`.
  - Computes `coord = project_coordinate(code)` and executes `field_[coord].store(tensor, std::memory_order_release)`.
  - Previous unharvested errors mapping to the same slot are overwritten (subsumed), making the arbiter immune to queue-full or OOM conditions regardless of failure rate. (Note: hash collisions between distinct error codes mapping to the same `coord` will also overwrite one another.)
- **Destructive Read (`try_harvest`):**
  - Atomically swaps the slot to `0` via `field_[coord].exchange(0, std::memory_order_acquire)`.
  - If `tensor != 0`, extracts `out_magnitude = static_cast<uint32_t>(tensor & 0xFFFFFFFF)` and returns `true`; otherwise returns `false`.
- **Initialization:** Constructor zero-initializes all `Capacity` slots using `std::memory_order_relaxed`.

## 4. Public API & Signatures

### `namespace slabflux::rte::error_topology`
- `using code_t = uint32_t;`
- `SLAB_FORCE_INLINE constexpr bool is_a(code_t error, code_t category) noexcept`

### `template <size_t Capacity = 1024> class orthogonal_error_arbiter`
- `orthogonal_error_arbiter() noexcept`
- `~orthogonal_error_arbiter() noexcept = default`
- `orthogonal_error_arbiter(const orthogonal_error_arbiter&) = delete`
- `orthogonal_error_arbiter& operator=(const orthogonal_error_arbiter&) = delete`
- `SLAB_FORCE_INLINE void record(error_topology::code_t code, uint32_t magnitude) noexcept`
- `SLAB_FORCE_INLINE bool try_harvest(error_topology::code_t code, uint32_t& out_magnitude) noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
