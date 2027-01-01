# Asymmetric Dispersion Matrix Queue ([`asymmetric_dispersion_queue.hpp`](../../../include/slabflux/core/asymmetric_dispersion_queue.hpp))

## 1. Architectural Overview
Conventional MPSC (Multi-Producer Single-Consumer) queues—such as mutex-guarded queues or single-ring-buffer atomics—force both producers and the single consumer to contend on shared head/tail cache lines and execute expensive `LOCK CMPXCHG` (CAS) instructions. Under high producer concurrency, this causes cache-line bouncing (false sharing), bus locking, and modulo-division stalls on the consumer's hot path, unnecessarily penalizing the consumer with multi-reader synchronization primitives such as continuously updated `tail` indices.

`asymmetric_dispersion_queue` is a wait-free-producer, zero-CAS lock-free-consumer MPSC pointer queue in `slabflux::core` built atop `physical_layout.hpp` and `hot_path_alignment.hpp`. By exploiting the structural asymmetry of the MPSC setup, it banishes all expensive CAS instructions from the consumer side: producers disperse across cache-line-aligned rows while the single consumer drains entries using plain acquire-loads and release-stores with predicated rotation. This design is suited for high-throughput fan-in channels where multiple worker or I/O threads feed a single logic or consumer thread.

## 2. Producer: Dispersive Spatial Scanning
Producers scan horizontally across the matrix on rows aligned to L1 cache lines. Their synchronization relies on `compare_exchange_strong`, which guarantees that an empty (`VACUUM`) cell can be claimed by at most one thread (`PLASMA`).
Because their starting rows are dispersed per thread, Producers write to physically isolated memory regions, avoiding False Sharing on multi-processor systems. The push operation is Wait-Free: there are no CAS spinloops.

### Synchronization Model
- **Producer:** Searches for a free `nullptr` slot via horizontal scanning (`compare_exchange_strong`); if unsuccessful, advances to the next row. Wait-Free.
- **Consumer:** Since Producers never overwrite existing `T*` values, the Consumer operates with a **Zero-CAS** method: it reads with a plain `load(acquire)` and clears the cell with `store(release)`. Lock-Free.

Eliminates all atomic Compare-And-Swap instructions from the Consumer side, drastically increasing the throughput of asymmetric channels.

## 3. Consumer: Zero-CAS (Lock-Free) Extraction
The queue's core breakthrough comes from the Consumer read cycle. Because Producers *only* overwrite `nullptr` with `T*` and never overwrite an existing `T*`, the Consumer is axiomatically safe when it finds a cell in the `PLASMA` state. It does not need a `LOCK CMPXCHG` (CAS) instruction to "lock" the memory cell.

The physics of reading:
1. **Acquire Load:** The Consumer fetches the pointer using a simple `load(std::memory_order_acquire)` instruction (on x86 this is a plain `MOV` instruction with zero barrier overhead).
2. **Release Store:** After extracting the pointer, the Consumer demotes the cell back to the `VACUUM` state via a `store(nullptr, std::memory_order_release)` instruction. At this point, Producers can see it as empty again.

This Zero-CAS model prevents the Consumer thread from locking the CPU memory bus, yielding substantial throughput gains in asymmetric scenarios (e.g., network packet processing by a single logic thread).

## 4. Branchless Rotation
In classic implementations, index wrap-around at boundaries is done using the modulo operator (`col % COLS`) or conditional jumps (`if (col >= COLS) col = 0;`).
The ADM model uses predicated (CMOV-friendly) subtraction:
```cpp
std::size_t col = (c_col_ + c);
if (col >= COLS) col -= COLS;
```
This guarantees that rotation does not stall the ALU integer divider circuits.

## API & Symbols Reference
- `struct cache_row`
- `cache_row()`
- `producer_seed()`
- `pop()`

## Internal Dependencies
- [`slabflux/core/physical_layout.hpp`](../../../include/slabflux/core/physical_layout.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
