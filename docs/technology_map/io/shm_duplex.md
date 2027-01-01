# SlabFlux I/O: SHM Duplex ([`slabflux/io/shm_duplex.hpp`](../../../include/slabflux/io/shm_duplex.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Inter-process communication over loopback sockets or kernel pipes incurs system-call overhead, kernel network-stack traversals, and extra buffer copies. At the same time, naive shared-memory queues degrade under lock contention, false sharing on adjacent head/tail atomics, and per-frame `is_primary_` role branching.
- **What It Is For & Where It Fits:** `slabflux::io::shm_duplex` provides a bidirectional, lock-free POSIX shared-memory transport between a `primary` and a `secondary` process (used, for example, by `slabflux::reactor`). It pairs `/<prefix>_ctrl` and `/<prefix>_data` shared-memory segments to exchange `transport::raw_tcp_frame` payloads between an `OutboundConduit` (with `PoolType` reclamation) and an `InboundConduit`, using hoisted role pointers, cache-line-isolated shadow cursors, and AVX-512 copies. Use it when two SlabFlux processes on the same host require low-latency, two-way frame exchange without kernel network-stack overhead.

## 1. Architectural Overview
- **Namespace**: `slabflux::io`
- **Role in SlabFlux**: `shm_duplex` provides a bidirectional, lock-free POSIX shared memory transport between a `primary` and a `secondary` process. It pairs two separate shared memory objects (`/<prefix>_ctrl` and `/<prefix>_data`) to carry `transport::raw_tcp_frame` payloads in both directions without kernel network stack overhead.
- **Execution & Memory Model**: Uses `shm_open`, `ftruncate`, and `mmap` (`MAP_SHARED`) to map a page-aligned `shm_control_block` and `shm_data_matrix`. Local shadow cursors and hoisted atomic/slot pointers eliminate `is_primary_` branching on the hot path.
- **Concurrency Model**: Dual unidirectional SPSC rings synchronized via `std::atomic<std::size_t>` with `memory_order_acquire` / `memory_order_release` and `_mm_sfence()` for burst visibility.

## 2. Data Structures, Memory Layout & Alignment

### `template <std::size_t Capacity = 512> class alignas(64) shm_duplex`
- **Compile-Time Invariant**:
  - `static_assert((Capacity & (Capacity - 1)) == 0, "SHM Ring Capacity must be an exact power of 2");`
- **Constants**:
  - `static constexpr std::size_t SLOT_STRIDE = 2048`
  - `static constexpr std::size_t MASK = Capacity - 1`
- **Nested Types**:
  - `struct alignas(64) shm_slot`:
    - `transport::raw_tcp_frame frame`
    - `char padding[SLOT_STRIDE - sizeof(transport::raw_tcp_frame)]`
  - `struct alignas(4096) shm_control_block`:
    - `alignas(64) std::atomic<std::size_t> tx_tail{0}`
    - `alignas(64) std::atomic<std::size_t> tx_head{0}`
    - `alignas(64) std::atomic<std::size_t> rx_tail{0}`
    - `alignas(64) std::atomic<std::size_t> rx_head{0}`
  - `struct alignas(4096) shm_data_matrix`:
    - `shm_slot tx_slots[Capacity]`
    - `alignas(4096) shm_slot rx_slots[Capacity]`
- **Instance State & Hoisted Pointers**:
  - File descriptors `shm_ctrl_fd_{-1}`, `shm_data_fd_{-1}`, mapped pointers `ctrl_{nullptr}`, `data_{nullptr}`, `is_primary_{false}`, and name buffers `ctrl_name_[128]`, `data_name_[128]`.
  - Cache-line-isolated local cursor caches: `local_tx_tail_`, `local_tx_head_`, `local_rx_head_`, `local_rx_tail_` (each `alignas(64)`).
  - Structural hoisting pointers (`remote_tx_head_`, `local_tx_tail_ptr_`, `local_tx_slots_`, `remote_rx_tail_`, `local_rx_head_ptr_`, `local_rx_slots_`) bound in the constructor according to `is_primary_`.

## 3. Algorithms, Concurrency & Invariants
1. **Role-Based Pointer Hoisting**:
   - Primary (`is_primary_ == true`): Zeroes `ctrl_` and `data_`, writes to `data_->tx_slots` (`ctrl_->tx_tail`), reads from `data_->rx_slots` (`ctrl_->rx_head`).
   - Secondary (`is_primary_ == false`): Swaps direction so its egress writes to `data_->rx_slots` (`ctrl_->rx_tail`) and its ingress reads from `data_->tx_slots` (`ctrl_->tx_head`).
2. **Egress Burst (`process_egress_burst`)**:
   - Checks cached ring fullness (`current_tail - local_tx_head_ >= Capacity`); if full, refreshes `local_tx_head_` via `remote_tx_head_->load(std::memory_order_acquire)` and returns if still full.
   - Pops up to `min(max_fillable, 32)` `core::tagged_pointer` items from `egress_conduit`.
   - For each frame: packs `connection_id` (upper 32 bits) and `payload_length` (lower 32 bits) into a single 64-bit write at the start of `frame`, then copies `payload_length` bytes using unrolled 64-byte `_mm512_loadu_si512` / `_mm512_storeu_si512` chunks plus a `std::memcpy` tail for `bytes_to_copy % 64`.
   - Executes `_mm_sfence()`, calls `pool.release_batch(release_ptrs, pulled)`, advances `local_tx_tail_`, and publishes `local_tx_tail_ptr_->store(local_tx_tail_, std::memory_order_release)`.
3. **Ingress Burst (`process_ingress_burst`)**:
   - If `current_head == local_rx_tail_`, refreshes `local_rx_tail_` via `remote_rx_tail_->load(std::memory_order_acquire)` and returns if still empty.
   - Packs up to `min(available, 32)` `core::tagged_pointer` references (`src_idx`, `&source_slots[src_idx].frame`) into `InboundConduit::value_type` tokens (supporting `embed_symmetry(...)`, `anchor_to_lightcone(...)`, or direct `tagged_pointer`), pushes via `ingress_conduit.push_batch(...)`, advances `local_rx_head_`, and publishes `local_rx_head_ptr_->store(local_rx_head_, std::memory_order_release)`.
4. **Teardown**: `~shm_duplex() noexcept` unmaps `ctrl_` and `data_`, closes both FDs, and unlinks both SHM segments if `is_primary_`.

## 4. Public API & Signatures
- **Constructor & Destructor**:
  ```cpp
  explicit shm_duplex(std::string_view name_prefix, bool is_primary)
  ~shm_duplex() noexcept
  ```
- **Egress & Ingress Burst Processors**:
  ```cpp
  template <typename OutboundConduit, typename PoolType>
  SLAB_FORCE_INLINE void process_egress_burst(OutboundConduit& egress_conduit, PoolType& pool) noexcept

  template <typename InboundConduit>
  SLAB_FORCE_INLINE void process_ingress_burst(InboundConduit& ingress_conduit) noexcept
  ```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/memory.hpp`](../../../include/slabflux/core/memory.hpp)
- [`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
