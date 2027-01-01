# SlabFlux HW: Spin Backoff (`slabflux/hw/spin_backoff.hpp`)

## 1. Architectural Overview
- **Namespace:** `slabflux::hw`

Tight busy-wait loops without backoff saturate CPU execution pipelines, starve sibling SMT hardware threads on the same physical core, and risk CPU starvation or livelock under prolonged contention in oversubscribed environments; conversely, immediately yielding or sleeping on every poll adds unnecessary OS scheduler overhead during sub-microsecond waits.

`spin_backoff` (`slabflux::hw`) addresses this trade-off with a three-tier escalation schedule (`_mm_pause()` → `std::this_thread::yield()` → `50 µs` sleep) driven by a caller-owned `spin_count`. Polling loops, lock-free wait paths, and synchronization primitives across SlabFlux call it when waiting on atomics or ring readiness to balance sub-microsecond responsiveness with SMT and OS scheduler fairness.

## 2. Data Structures & Memory Layout
This header defines no structs, classes, or enums. Backoff progression is tracked externally via the caller-owned `uint32_t& spin_count` reference.

## 3. Algorithms & Invariants
On each invocation, `spin_backoff(uint32_t& spin_count)` executes `_mm_pause()`, increments `spin_count`, and applies a three-tier escalation schedule:
1. **`spin_count <= 1000`:** Executes `_mm_pause()` only, avoiding OS scheduler calls during sub-microsecond contention while yielding pipeline resources to sibling hardware threads.
2. **`1000 < spin_count <= 5000`:** Calls `std::this_thread::yield()` to surrender the remaining OS time slice to other runnable threads.
3. **`spin_count > 5000`:** Sleeps via `std::this_thread::sleep_for(std::chrono::microseconds(50))` and resets `spin_count = 0` so the escalation cycle restarts if contention persists.

## 4. Public API & Usage
```cpp
namespace slabflux::hw {
    inline void spin_backoff(uint32_t& spin_count);
}
```
- **`spin_backoff(uint32_t& spin_count)`**: Executes `_mm_pause()`, increments `spin_count`, yields after `1000` spins, and sleeps `50` microseconds (resetting `spin_count` to `0`) after `5000` spins.

### Usage Example
```cpp
#include "slabflux/hw/spin_backoff.hpp"
#include <atomic>

void wait_for_flag(const std::atomic<bool>& ready) {
    uint32_t spins = 0;
    while (!ready.load(std::memory_order_acquire)) {
        slabflux::hw::spin_backoff(spins);
    }
}
```

## 5. Headers & Related Docs
- **Header:** [`include/slabflux/hw/spin_backoff.hpp`](../../../include/slabflux/hw/spin_backoff.hpp)
- **Related Headers:**
  - [`include/slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp) (`cpu_pause()`)
- **Related Docs:**
  - [Intrinsics Docs](./intrinsics.md)
  - [HW Index](./hw.index.md)
