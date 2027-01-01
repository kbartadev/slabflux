# Orthogonal Manifold ([`orthogonal_manifold.hpp`](../../../include/slabflux/core/orthogonal_manifold.hpp))

## 1. Architectural Overview
Traditional 1D lock-free MPMC queues force all producers and consumers to contend on shared `head` and `tail` atomic counters, saturating the CPU inter-core interconnect with RFO cache-line invalidation traffic and requiring epoch or sequence counters to prevent ABA bugs.

`orthogonal_manifold` in `slabflux::core` is an orthogonal dimensional-routing MPMC queue that eliminates shared `head`/`tail` pointers by scattering threads across a two-dimensional grid whose rows (`CacheLineRow`) are aligned to the exact size of an L1 cache line (64 bytes). Producers scan horizontally on thread-seeded rows (wait-free bounded `push`), while consumers scan vertically across columns (lock-free `pop`), bounding producer-consumer intersection to at most one cell per cycle and eliminating ABA counters via unidirectional `VACUUM`/`PLASMA` pointer transitions. It is suited for high-contention pointer handoff where strict FIFO ordering is not required and cache-line contention scattering is prioritized.

## 1. Topological Dimensional Routing
The primary bottleneck of classic MPMC (Multi-Producer Multi-Consumer) data structures is topological one-dimensionality. Because every thread contends on a single global `head` or `tail` atomic counter, the CPU inter-core interconnect bus (QPI/Infinity Fabric) becomes saturated by RFO (Read-For-Ownership) cache-line invalidation storms.

## Synchronization Model
- **Producer (Wait-Free Bounded):** Starts on its own row (Cache Line) based on thread seed and scans horizontally. Zero producer-producer contention within the row.
- **Consumer (Lock-Free):** Scans vertically, intersecting cache lines. A consumer and a producer can collide on at most a single matrix cell.
- **State Machine:** Two-state (Vacuum/Plasma). No epoch or sequence counters; ABA safety derives from strict unidirectional state transitions and recycling phase delay.

`orthogonal_manifold` discards the linear chain and organizes memory as a **two-dimensional matrix (grid)**.
- **Producers** scan horizontally in row-major order.
- **Consumers** advance vertically in column-major order.
- **Intersection:** Geometry mathematically guarantees that a Producer and a Consumer intersect at most once per traversal cycle, radically dispersing physical contention (Contention Scattering).

## 2. Bipartite (Two-State) Memory Model
There are no tickets, sequence counters, or ABA version tags (epoch tags). Matrix cells (`std::atomic<T*>`) follow a purely ontological state machine:
- `VACUUM`: The cell is empty (`nullptr`).
- `PLASMA`: The cell contains valid data (`T*`).

Synchronization safety is guaranteed by the strict unidirectionality of transitions: Producers may only trigger `VACUUM -> PLASMA`, while Consumers may only trigger `PLASMA -> VACUUM` via atomic `compare_exchange_strong`. Because there is no numeric counter that can overflow, the classic ABA problem cannot occur.

## 3. L1 Cache Geometry and MESI Protocol
The grid dimensions are not arbitrary. A single matrix row is sized to fill exactly one physical L1 Cache line (`alignas(64)` or `std::hardware_destructive_interference_size`).
Because a Producer scans its row horizontally, the memory controller promotes the entire cache line to `Exclusive` (E) or `Modified` (M) state for that CPU core. Thus, the Producer can operate for up to $N$ iterations without neighboring threads invalidating its cache line (reducing False Sharing to zero).

## 4. Synchronization Dynamics
- **Wait-Free Bounded Push**: The Producer never enters a CAS spin-loop. If a cell is in the `PLASMA` state (or another thread won the CAS race), it advances its internal thread-local cursor in `O(1)` time and moves on. If the grid is full, it returns immediately.
- **Lock-Free Pop**: The Consumer scans vertically. There is no spin-waiting on `nullptr`.

## API & Symbols Reference
- `struct CacheLineRow`
- `CacheLineRow()`
- `thread_seed()`
- `push()`
- `pop()`

## Internal Dependencies
- [`slabflux/core/physical_layout.hpp`](../../../include/slabflux/core/physical_layout.hpp)
