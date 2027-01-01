# Pendulum SPSC Conduit ([`pendulum_spsc_conduit.hpp`](../../../include/slabflux/core/pendulum_spsc_conduit.hpp))

## 1. Architectural Overview
Conventional Single-Producer Single-Consumer (SPSC) ring buffers wrap indices back to `0` (`index & (Capacity - 1)`) and maintain shared `head`/`tail` atomic counters. This wrap-around discontinuity stalls hardware L1/L2 spatial prefetchers and disrupts branch prediction, while shared cursor counters introduce cross-core cache-line traffic.

`pendulum_spsc_conduit<T, Capacity>` addresses these bottlenecks with a wait-free, zero-CAS SPSC pointer queue that traverses a fixed linear array back and forth (boustrophedon stride `+1` / `-1`) and synchronizes directly on the `slots_` pointer array (`nullptr` vs. published `T*`). It is designed for 1:1 thread-to-thread payload handoff when hardware prefetcher continuity and zero shared-metadata contention are required.

## 1. Hardware Limitations of Ring Buffers
99% of industry-standard Single-Producer Single-Consumer (SPSC) solutions use a ring buffer with circular indexing (`index & (Capacity - 1)`). While algorithmically simple, it has a fatal flaw for hardware: **Wrap-around Discontinuity**.
Modern CPU (Intel/AMD) L1/L2 Cache Prefetcher circuits prefetch data from memory based on strict linear patterns (Strides). When a ring buffer reaches the end of the array and jumps back to index `0`, the hardware prefetcher stalls (losing momentum), causing cache misses, TLB (Translation Lookaside Buffer) stalls, and pipeline bubbles.

### Architectural Concept
Pendulum-Wavefront (Boustrophedon) traversal SPSC queue. Solves the Branch Predictor and Spatial Prefetcher breaks caused by circular wrap-around jumps in classic ring buffers.
Instead of jumping to zero at the end, the cursor reverses direction (switching from $+1$ stride to $-1$) and scans memory physically backward.

### Synchronization Model
Zero shared metadata. There are no shared `head` and `tail` indices; synchronization is distributed directly across the data array (`std::atomic<T*>`).
- Zero-CAS `load-acquire` / `store-release` model on both sides.
- Optimal hardware prefetching thanks to 100% contiguous linear traversal.

## 2. Pendulum-Wavefront (Boustrophedon) Traversal
`pendulum_spsc_conduit` abandons the circle and treats memory as a **finite, linear segment**.
Threads start from index `0` to `N-1` (stride: $+1$). When they reach the end of the array, instead of jumping to zero, they **reverse** and traverse physically backward along $(N-2) \to 0$ (stride: $-1$). They repeat this indefinitely, much like the motion of a pendulum.

## 3. Memory Model and Isolation
The structure completely eliminates shared metadata:
- No global `head` and `tail` atomic counters.
- Producer and Consumer each use an exclusively private (local) state struct (index + stride) isolated onto separate L1 Cache lines (`alignas(64)`). They never read each other's cursor position.
- Synchronization happens 100% inside the memory grid itself via the ontological state of cells (`VACUUM` vs `PLASMA`) with `load(acquire)` and `store(release)` memory orderings. Zero-CAS operation with a Wait-Free guarantee on both sides.

## 4. Processor Performance Impact
1. **Prefetcher Optimization:** Because the direction reversal is completely organic, the Spatial Prefetcher can accurately anticipate the next memory block (Intel L2 Prefetchers natively track "forward, then backward" patterns after a brief learning phase).
2. **BTB (Branch Target Buffer) Prediction:** Boundary checking is a conditional branch:
   ```cpp
   if (index == Capacity) { stride = -1; ... }
   ```
   Because the reversal occurs deterministically every `N`-th iteration, the CPU Branch Predictor maps the pattern accurately, guaranteeing near-100% branch prediction accuracy.
3. **Capacity Management (Bound Check):** Queue Full and Empty conditions are handled directly on the data array. Because both threads oscillate along the same path, the Producer physically cannot lap the Consumer on the grid without encountering unread `PLASMA` blocks.

## API & Symbols Reference
- `struct cursor_state`
- `advance()`
- `try_push()`
- `try_pop()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
