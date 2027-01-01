# Foundation: Orthogonal Error Arbiter ([`slabflux/rte/orthogonal_error_arbiter.hpp`](../../../include/slabflux/rte/orthogonal_error_arbiter.hpp))

## 1. Theoretical & Hardware Foundation
Classical error handling (exceptions, `errno`, or queued error rings) either introduces unpredictable control-flow unwinding or risks unbounded memory growth and backpressure during failure storms. The `orthogonal_error_arbiter` models error reporting as wait-free, fixed-capacity slot overwrites indexed by a multiplicative hash, eliminating dynamic allocation, queues, and compare-and-swap (CAS) retry loops.

- **Prime-Factor Error Topology (Gödel Numbering):** Base error dimensions are assigned distinct prime numbers (`2`, `3`, `5`, `7`), and compound errors are defined as products with additional primes. Category membership reduces to a single modulo divisibility check (`(error % category) == 0`) with no polymorphism or lookup tables.
- **Wait-Free Subsumption Field:** Errors are projected into a power-of-two array of `std::atomic<uint64_t>` slots using Knuth's multiplicative hash (`(code * 2654435761U) & (Capacity - 1)`). Producers pack `[32-bit code | 32-bit magnitude]` and issue a single `store(..., std::memory_order_release)`, overwriting any prior value in that slot. Consumers atomically harvest and clear a slot in one `exchange(0, std::memory_order_acquire)` operation.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/rte/orthogonal_error_arbiter.hpp`](../../../include/slabflux/rte/orthogonal_error_arbiter.hpp)
- **Namespace:** `slabflux::rte`
- **Verified Symbols & Behavior:**
  - `namespace error_topology`:
    - `using code_t = uint32_t;`
    - Base primes: `base_hardware = 2`, `base_network = 3`, `base_compute = 5`, `base_storage = 7`.
    - Compound products: `net_timeout = base_network * 11`, `net_corrupt = base_network * 13`, `hw_thermal = base_hardware * 17`, `hw_numa_fault = base_hardware * 19`, `logic_nan = base_compute * 23`.
    - `is_a(code_t error, code_t category)`: Returns `(error % category) == 0`.
  - `template <size_t Capacity = 1024> class alignas(64) orthogonal_error_arbiter`:
    - Enforces power-of-two `Capacity` via `static_assert((Capacity & (Capacity - 1)) == 0, ...)`.
    - `alignas(64) std::atomic<uint64_t> field_[Capacity]`: Zero-initialized in constructor with `std::memory_order_relaxed`.
    - `project_coordinate(code_t code)`: Computes `(code * 2654435761U) & (Capacity - 1)`.
    - `record(code_t code, uint32_t magnitude)`: Stores `(static_cast<uint64_t>(code) << 32) | magnitude` into `field_[coord]` with `std::memory_order_release`.
    - `try_harvest(code_t code, uint32_t& out_magnitude)`: Executes `field_[coord].exchange(0, std::memory_order_acquire)`; if non-zero, writes `static_cast<uint32_t>(tensor & 0xFFFFFFFF)` to `out_magnitude` and returns `true`.

## 3. References
1. **Gödel, K.** (1931). *Über formal unentscheidbare Sätze der Principia Mathematica und verwandter Systeme I*. (Prime factorization as a mathematical basis for structural topological encoding).
2. **Knuth, D. E.** (1998). *The Art of Computer Programming, Volume 3: Sorting and Searching*. (Multiplicative hashing for uniform spatial distribution).
3. **Dijkstra, E. W.** (1974). *Self-stabilizing systems in spite of distributed control*. CACM. (Subsumption and state-overwriting for autonomic system stabilization).
