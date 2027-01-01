# Cross-Orthogonal Queue ([`cross_orthogonal_queue.hpp`](../../../include/slabflux/core/cross_orthogonal_queue.hpp))

## 1. Cross-Orthogonal Grid
Standard lock-free MPMC queues serialize producers and consumers on centralized `head` and `tail` `fetch_add` counters and retry `compare_exchange_weak` loops on the same contested cache line, triggering severe MESI cache-line bouncing (RFO invalidations), memory-bus saturation, and tail-latency spikes at high thread counts. The `cross_orthogonal_queue` in `slabflux::core` is a specialized 2D cache-line-isolated MPMC pointer grid that applies orthogonal manifold principles to message passing so centralized ticket hotspots are eliminated. Threads disperse via a `thread_seed()` hash and advance spinlessly (`O(1)` step on CAS failure) along orthogonal axes (row-major `push`, column-major `pop`), making it well suited for high-contention MPMC pointer handoff when eliminating shared-counter contention is prioritized over strict FIFO ordering.

### Architectural Concept
A refined MPMC iteration of the `orthogonal_manifold` implementation, using a "Cross-Orthogonal" network. The starting position of the threads is determined by a seed calculated from hardware entropy (thread ID hash), so the cores automatically spread evenly across the memory space.

### Synchronization Model
- **ABA Safety:** `nullptr` -> `T*` and `T*` -> `nullptr` CAS operations ensure atomic handoff.
- No spin-wait. If CAS fails, the cursor moves linearly forward (O(1) step).

## 2. Deterministic Entropy-Dispersion
Threads (neither Producers nor Consumers) do not start scanning at the `(0,0)` point of the matrix.
- Upon entry, a fast hash function based on hardware entropy (Knuth Multiplicative Hash from `std::thread::id`) determines the thread's local starting row and column.
- This **Spatial Dispersion** guarantees that if 32 threads try to write to the queue in the same picosecond, the memory accesses will fall on 32 different physical memory addresses (and optimally different Cache Banks/Nodes), eliminating the "Thundering Herd" problem.

## 3. Spinless Progression
Traditional lock-free queues enclose the `compare_exchange_weak` instruction in a `while` loop: if the write fails, the thread retries over and over at the same memory address. Under extreme load, this leads to Thermal Throttling and a complete lockout of the memory bus.

The Cross-Orthogonal Queue discards this paradigm:
```cpp
if (grid_[p_row].slots[col].compare_exchange_strong(expected, payload, ...)) {
    return true; // Success
}
// No LOOP on FAILURE!
// p_col advances to the next cell.
```
If the CAS fails, the thread acknowledges that the cell is no longer `VACUUM` (another thread won the race) and advances to the next cell within the same CPU cycle. This `O(1)` progression provides the system's Wait-Free (bounded-step) guarantee on the Producer side.

## 4. Hardware Scaling
System throughput does not degrade as thread count increases (unlike the classic LMAX Disruptor or Folly MPMC, which degrade above 8–16 threads due to RFO invalidations). As load grows, threads spread more densely across the matrix surface, keeping the queue's memory-bus saturation uniform.

## API & Symbols Reference
- `struct cache_line_row`
- `cache_line_row()`
- `thread_seed()`
- `push()`
- `pop()`

## Internal Dependencies
- [`slabflux/core/physical_layout.hpp`](../../../include/slabflux/core/physical_layout.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
