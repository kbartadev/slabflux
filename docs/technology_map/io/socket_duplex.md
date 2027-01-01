# SlabFlux I/O: Socket Duplex ([`slabflux/io/socket_duplex.hpp`](../../../include/slabflux/io/socket_duplex.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Standard POSIX socket loops that issue one `recv`/`send` syscall per packet and rebuild `mmsghdr`/`iovec` descriptors on every poll iteration incur excessive kernel context switches and stack-initialization overhead.
- **What It Is For & Where It Fits:** `slabflux::io::socket_duplex` is a legacy POSIX syscall-based bidirectional I/O adapter over a single socket file descriptor `fd_`. It combines batched non-blocking `::recvmmsg` ingress (acquiring buffers from `InboundPool`, dispatching to `PipelineLogic::on_raw_frame`, and releasing) with batched `::sendmmsg` egress (draining `OutboundConduit` and releasing to `OutboundPool`) in a single `poll()` pass. Use it only for legacy or non-kernel-bypass socket integrations where ingress and egress share one file descriptor.

## 1. Architectural Overview
- **Namespace**: `slabflux::io`
- **Role in SlabFlux**: `socket_duplex` is a legacy POSIX syscall-based bidirectional I/O engine operating over a single socket file descriptor `fd_`. It unifies non-blocking vectorized ingress (`::recvmmsg`) and egress (`::sendmmsg`) into a single `poll()` pass to minimize context-switch overhead when kernel-bypass transports are not used.
- **Execution & Memory Model**: Pre-allocates `mmsghdr` and `iovec` arrays of size `BATCH_SIZE = 32` as class members, eliminating per-poll struct initialization of `msg_iov` / `msg_iovlen`. Packet buffers are allocated from `in_pool_` for ingress and reclaimed to `in_pool_` / `out_pool_` immediately after dispatch.
- **Concurrency Model**: Single-threaded polling loop (`SLAB_HOT void poll() noexcept`) interacting with thread-safe or SPSC `InboundPool`, `OutboundConduit`, and `OutboundPool` abstractions.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename EventType, typename PipelineLogic, typename InboundPool, typename OutboundConduit, typename OutboundPool> class alignas(64) socket_duplex`
- `static constexpr uint32_t BATCH_SIZE = 32`: Maximum messages per `recvmmsg` / `sendmmsg` syscall.
- `int fd_`: POSIX socket file descriptor.
- `PipelineLogic& logic_`: Downstream handler invoked via `logic_.on_raw_frame(rx_batch[i], rx_msgs_[i].msg_len)`.
- `InboundPool& in_pool_`: Pool supplying `EventType*` buffers for incoming packets.
- `OutboundConduit& out_conduit_`: Conduit supplying outbound `EventType*` batches via `pop_batch`.
- `OutboundPool& out_pool_`: Pool to which transmitted outbound buffers are returned.
- `alignas(64) uint64_t ingress_drops_{0}`: Cache-line-aligned counter incremented whenever `logic_.on_raw_frame(...)` returns `false`.
- `struct mmsghdr rx_msgs_[BATCH_SIZE]`, `struct iovec rx_iovs_[BATCH_SIZE]`: Pre-wired ingress scatter/gather arrays.
- `struct mmsghdr tx_msgs_[BATCH_SIZE]`, `struct iovec tx_iovs_[BATCH_SIZE]`: Pre-wired egress scatter/gather arrays.

## 3. Algorithms, Concurrency & Invariants
1. **Ingress Pass (`recvmmsg`)**:
   - Allocates up to `BATCH_SIZE` buffers into `EventType* rx_batch[BATCH_SIZE]` using `in_pool_.make_batch(rx_batch, BATCH_SIZE)` if available, or falling back to `in_pool_.make_raw()` in a loop.
   - If `allocated > 0` (`SL_EXPECT_TRUE`): binds each `rx_iovs_[i]` to `rx_batch[i]` with `iov_len = sizeof(EventType)`, then calls `::recvmmsg(fd_, rx_msgs_, static_cast<unsigned int>(allocated), MSG_DONTWAIT, nullptr)`.
   - For `0 .. received - 1`, invokes `logic_.on_raw_frame(rx_batch[i], rx_msgs_[i].msg_len)` and increments `ingress_drops_` on `false`.
   - Releases all `allocated` buffers back to `in_pool_` via `in_pool_.release_batch(rx_batch, allocated)` or per-element `in_pool_.release(...)`.
2. **Egress Pass (`sendmmsg`)**:
   - Pops up to `BATCH_SIZE` pointers from `out_conduit_.pop_batch(tx_batch, BATCH_SIZE)`.
   - If `tx_count > 0`, binds `tx_iovs_[i]` to `tx_batch[i]` (`iov_len = sizeof(EventType)`), calls `::sendmmsg(fd_, tx_msgs_, tx_count, MSG_DONTWAIT)`, and releases all `tx_count` buffers to `out_pool_` via `release_batch` or per-element `release`.

## 4. Public API & Signatures
- **Constructor**:
  ```cpp
  socket_duplex(int fd, PipelineLogic& logic, InboundPool& in_pool,
                OutboundConduit& out_q, OutboundPool& out_pool)
  ```
- **Hot-Path Poller**:
  ```cpp
  SLAB_HOT void poll() noexcept
  ```
- **Accessors**:
  ```cpp
  [[nodiscard]] int get_fd() const noexcept
  [[nodiscard]] uint64_t get_ingress_drops() const noexcept
  ```

## 5. Internal Dependencies
- [`slabflux/io/socket_ingress.hpp`](../../../include/slabflux/io/socket_ingress.hpp)
- [`slabflux/io/socket_egress.hpp`](../../../include/slabflux/io/socket_egress.hpp)
