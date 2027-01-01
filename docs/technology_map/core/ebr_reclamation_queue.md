# SlabFlux Core: EBR Reclamation Queue ([`slabflux/core/ebr_reclamation_queue.hpp`](../../../include/slabflux/core/ebr_reclamation_queue.hpp))

## 1. Architectural Overview
Immediately freeing or recycling objects in lock-free concurrent structures risks use-after-free bugs when concurrent readers still hold raw pointers, while `std::shared_ptr` reference counting introduces atomic contention and cache-line bouncing on read-heavy paths. `slabflux::core::ebr_reclamation_queue` solves this as the deferred lock-free graveyard in SlabFlux's Epoch-Based Reclamation (EBR) pipeline within the `slabflux::core` namespace. It buffers retired object pointers paired with their `retirement_epoch` inside a bounded single-producer/single-consumer ring conduit (`spsc_ring_conduit`), allowing a reclamation pass to recycle pointers back to their originating memory pool once the global `safe_epoch` advances past their retirement epoch. Subsystems such as `public_tcp_gateway` and `tls_handshake_machine` pair it with `epoch_manager` to safely reclaim retired objects without per-object atomic overhead.

## 2. Data Structures, Memory Layout & Alignment
- **`template <typename T, size_t Capacity = 4096> class alignas(64) ebr_reclamation_queue`**:
  - Aligned to 64 bytes (`alignas(64)`) to prevent false sharing with adjacent structures.
  - **`struct deferred_node`**:
    - `T* ptr`: Pointer to the retired object awaiting reclamation.
    - `uint64_t retirement_epoch`: Epoch value at the time the object was retired.
  - **`spsc_ring_conduit<deferred_node, Capacity> graveyard_`**: Bounded lock-free SPSC ring buffer storing `deferred_node` entries in chronological retirement order.

## 3. Algorithms, Concurrency & Invariants
- **Retirement (`retire`)**:
  - Reserves a single slot in `graveyard_` via `graveyard_.get_reserved_slot(0)`.
  - If the ring is full (`!slot`, marked `SL_EXPECT_FALSE`), returns `false` without modifying state.
  - Writes `ptr` and `current_epoch` into the slot and publishes it with `graveyard_.commit_n(1)`.
- **Chronological Scavenging (`scavenge`)**:
  - Queries the number of queued nodes via `graveyard_.available_to_peek()`.
  - Iterates sequentially from index `0` to `available - 1` using `graveyard_.get_peek_slot(i)`.
  - While `node->retirement_epoch < safe_epoch`, calls `pool.release(node->ptr)` and increments `reclaimed`.
  - Breaks immediately on the first node where `node->retirement_epoch >= safe_epoch`, relying on the invariant that entries are enqueued in monotonically non-decreasing chronological epoch order.
  - If `reclaimed > 0`, advances the ring consumer cursor in a single batch via `graveyard_.consume_n(reclaimed)`.

## 4. Public API & Signatures
- `SLAB_HOT bool retire(T* ptr, uint64_t current_epoch) noexcept` — Enqueues `ptr` bound to `current_epoch`; returns `true` on success or `false` if the graveyard ring is full.
- `template <typename PoolType> SLAB_HOT void scavenge(uint64_t safe_epoch, PoolType& pool) noexcept` — Reclaims all leading entries whose `retirement_epoch < safe_epoch` by calling `pool.release(node->ptr)`.

## 5. Internal Dependencies
- [`slabflux/core/spsc_ring_conduit.hpp`](../../../include/slabflux/core/spsc_ring_conduit.hpp)
