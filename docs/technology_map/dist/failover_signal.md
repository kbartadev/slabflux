# SlabFlux Dist: Failover Signal

**Header:** [`include/slabflux/dist/failover_signal.hpp`](../../../include/slabflux/dist/failover_signal.hpp)  
**Namespace:** `slabflux::dist`

## 1. Architectural Overview
Traditional distributed failover relies on network heartbeats and socket timeout intervals, which take milliseconds to seconds to detect a crashed or thermally halted node and cannot report the exact last processed sequence number when the network stack is compromised. `failover_signal.hpp` (`failover_signal`) addresses this with a lock-free, zero-allocation predictive failover handshake over shared memory (SHM). During a panic or thermal halt, an active node writes a `last_breath_packet` containing its `last_valid_lsn`, `reason_code`, and `__rdtsc()` timestamp directly into a pre-mapped SHM slot via `emit_last_breath()`, allowing an external platform monitor or standby node (such as `gateway_node`) to observe the exact state boundary and halt reason immediately without waiting for network timeouts.

## 2. Data Structures & Memory Layout
- **`struct last_breath_packet`**:
  - `uint64_t last_valid_lsn` — Last valid Logical Sequence Number processed prior to halt.
  - `uint32_t reason_code` — Numeric panic or thermal halt reason code.
  - `uint64_t tsc_timestamp` — Hardware Time Stamp Counter (`__rdtsc()`) captured at emission.
- **`class failover_signal`**:
  - `last_breath_packet* shared_shm_area_` — Private pointer to the shared-memory `last_breath_packet` slot.

## 3. Algorithms & Invariants
- **Last-Breath Emission (`emit_last_breath`)**:
  - Writes `lsn`, `reason`, and `__rdtsc()` directly into `shared_shm_area_->last_valid_lsn`, `shared_shm_area_->reason_code`, and `shared_shm_area_->tsc_timestamp`.
  - Executes without heap allocation, locks, or exceptions (`noexcept`).
- **Preconditions & Current State**:
  - `emit_last_breath` assumes `shared_shm_area_` already points to a valid, mapped shared-memory `last_breath_packet` and performs no null check.
  - The current header defines no public constructor or setter to initialize `shared_shm_area_`.

## 4. Public API & Usage
```cpp
namespace slabflux::dist {
    struct last_breath_packet {
        uint64_t last_valid_lsn;
        uint32_t reason_code;
        uint64_t tsc_timestamp;
    };

    class failover_signal {
        last_breath_packet* shared_shm_area_;
    public:
        void emit_last_breath(uint64_t lsn, uint32_t reason) noexcept;
    };
}
```

## 5. Headers & Related Docs
- Header: [`include/slabflux/dist/failover_signal.hpp`](../../../include/slabflux/dist/failover_signal.hpp)
- Related Docs: [`dist.index.md`](./dist.index.md), [`blueprint_dist.md`](./blueprint_dist.md), [`gateway_node.md`](./gateway_node.md)
