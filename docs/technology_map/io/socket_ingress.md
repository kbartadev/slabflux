# SlabFlux I/O: socket_ingress ([`slabflux/io/socket_ingress.hpp`](../../../include/slabflux/io/socket_ingress.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Reading packets individually via `recv()` or allocating per-packet heap buffers on ingress introduces syscall overhead and allocator jitter.
- **What It Is For & Where It Fits:** `slabflux::io::socket_ingress` is the legacy POSIX syscall-based ingress adapter for non-critical management traffic or legacy socket bridging. In each `poll()`, it acquires up to 32 `EventType*` buffers from `pool_`, receives packets via a single non-blocking `::recvmmsg`, dispatches each frame synchronously to `logic_.on_raw_frame(...)` (tracking rejections in `drop_count_`), and immediately returns all buffers to `pool_`. Use it when ingesting standard OS socket traffic into a `PipelineLogic` handler.

## 1. Architectural Overview
- **Namespace**: `slabflux::io`
- **Role in SlabFlux**: `socket_ingress` is the legacy POSIX syscall-based ingress adapter for non-critical management traffic or legacy socket bridging. It harvests packets from a socket file descriptor `fd_` using `::recvmmsg` into pre-allocated `EventType` buffers from `pool_` and dispatches them to `logic_`.
- **Execution & Memory Model**: Uses pre-allocated member `mmsghdr msgs_[32]` and `iovec iovs_[32]` arrays to execute non-blocking batched receives (`MSG_DONTWAIT`), incurring the standard kernel-to-user copy into `pool_`-allocated buffers.
- **Concurrency Model**: Single-poller `SLAB_HOT void poll() noexcept` loop that acquires up to 32 buffers from `pool_`, dispatches received frames synchronously via `logic_.on_raw_frame(...)`, and immediately releases all acquired buffers back to `pool_`.

## 2. Data Structures, Memory Layout & Alignment

### `template <typename EventType, typename PipelineLogic, typename PoolType> class alignas(64) socket_ingress`
- `int fd_`: Source POSIX socket file descriptor.
- `PipelineLogic& logic_`: Downstream handler invoked with `(batch[i], msgs_[i].msg_len)`.
- `PoolType& pool_`: Memory pool providing `EventType*` buffers.
- `alignas(64) uint64_t drop_count_{0}`: Cache-line-aligned counter incremented when `logic_.on_raw_frame(...)` returns `false`.
- `struct mmsghdr msgs_[32]`, `struct iovec iovs_[32]`: Pre-wired scatter/gather structures initialized in the constructor.

## 3. Algorithms, Concurrency & Invariants
1. **Batch Allocation**: Acquires up to 32 `EventType*` pointers into `batch[32]` via `pool_.make_batch(batch, 32)` if available, or `pool_.make_raw()` in a loop. Returns early if `allocated == 0` (`SL_EXPECT_FALSE`).
2. **Vector Syscall**: Binds `iovs_[i].iov_base = batch[i]` and `iovs_[i].iov_len = sizeof(EventType)` for `0 .. allocated - 1`, then invokes `::recvmmsg(fd_, msgs_, static_cast<unsigned int>(allocated), MSG_DONTWAIT, nullptr)`.
3. **Dispatch & Reclamation**:
   - If `received > 0` (`SL_EXPECT_TRUE`), calls `logic_.on_raw_frame(batch[i], msgs_[i].msg_len)` for `0 .. received - 1` and increments `drop_count_` on `false`.
   - Releases all `allocated` buffers back to `pool_` via `pool_.release_batch(batch, allocated)` if available, or `pool_.release(batch[i])` per item.

## 4. Public API & Signatures
- **Constructor**:
  ```cpp
  socket_ingress(int fd, PipelineLogic& logic, PoolType& pool)
  ```
- **Hot-Path Poller**:
  ```cpp
  SLAB_HOT void poll() noexcept
  ```
- **Telemetry Accessor**:
  ```cpp
  [[nodiscard]] uint64_t get_drops() const noexcept
  ```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp)
