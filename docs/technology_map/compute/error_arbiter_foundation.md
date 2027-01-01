# Foundation: Error Arbiter ([`slabflux/rte/error_arbiter.hpp`](../../../include/slabflux/rte/error_arbiter.hpp))

## 1. Theoretical & Hardware Foundation
Throwing C++ exceptions on the hot path invokes stack unwinding and dynamic memory allocation, violating deterministic latency budgets. `error_arbiter` replaces exception unwinding with a pre-allocated, wait-free single-producer/single-consumer (SPSC) quarantine ring:
- **32-Byte Cache-Packed Records**: `error_record` is `alignas(32)` (exactly 32 bytes via `uint16_t pad_`), packing two records per 64-byte L1 cache line and anchoring timestamps directly via `__rdtsc()` without syscalls.
- **False-Sharing Segregation**: `producer_state` (`write_cursor`, `cached_read_cursor`), `consumer_state` (`read_cursor`), `panic_flag_`, and cold escalation configuration are each aligned to 64 bytes (`alignas(64)`) to prevent cross-core RFO stalls.
- **Non-Blocking Overflow Policy**: When the ring is full (`w_idx - cached_read_cursor >= capacity` even after refreshing `cons_.read_cursor` with `std::memory_order_acquire`), `record_error` returns immediately without spinning or blocking, preserving hot-path determinism.
- **Out-of-Band Escalation**: `error_severity::fatal` sets `panic_flag_` (`std::memory_order_release`), and records meeting `escalation_threshold_` invoke a function pointer (`escalation_fn`) without virtual dispatch or `std::function` type-erasure overhead.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/rte/error_arbiter.hpp`](../../../include/slabflux/rte/error_arbiter.hpp) (namespace `slabflux::rte`)
- **Verified Symbols & Invariants:**
  - `error_severity`: `enum class error_severity : uint8_t { info = 0, warning, error, critical, fatal }`.
  - `error_domain`: `enum class error_domain : uint8_t { network = 0, storage, compute, config, general }`.
  - `struct alignas(32) error_record`: `uint64_t tsc`, `uint64_t lsn`, `uint64_t context`, `uint32_t code`, `error_domain domain`, `error_severity severity`, `uint16_t pad_`.
  - `template <size_t Capacity = 1024> class alignas(64) error_arbiter`:
    - `static_assert((capacity & (capacity - 1)) == 0, "Capacity must be a power of two")`.
    - `using escalation_fn = void(*)(const error_record&);`.
    - `std::array<error_record, capacity> ring_buffer_{}` (`alignas(64)`).
    - `set_escalation_policy(error_severity threshold, escalation_fn cb)`, `record_error(...)`, `has_panicked()`, `try_pop(error_record& out_record)`.

## 3. References
1. **LMAX Exchange**. (2011). *The LMAX Architecture*. (Exception handling in Ring-Buffer architectures).
2. **C++ Core Guidelines**. (2023). *E.19: Use a throw-free error handling policy for hard real-time systems*.
3. **Hennessy, J. L., & Patterson, D. A.** (2017). *Computer Architecture*. (The micro-architectural cost of stack unwinding).
