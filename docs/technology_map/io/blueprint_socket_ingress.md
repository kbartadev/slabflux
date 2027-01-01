# Blueprint: socket_ingress.hpp

**Header:** [`include/slabflux/io/socket_ingress.hpp`](../../../include/slabflux/io/socket_ingress.hpp)

## 1. Architectural Role
Legacy syscall-based ingress boundary in `slabflux::io` for non-critical management traffic or legacy socket bridging. Rather than `io_uring` or `AF_XDP` kernel bypass, it uses non-blocking vectored POSIX `::recvmmsg` calls to harvest up to 32 frames per poll and dispatch them synchronously into `PipelineLogic`. As noted in the header, this path incurs a mandatory kernel-to-user memory copy and is ~1000x slower than `uring_ingress`.

## 2. Core Components & API Quick-Reference
- **`template <typename EventType, typename PipelineLogic, typename PoolType> class alignas(64) socket_ingress`**
  - **Constructor:** `socket_ingress(int fd, PipelineLogic& logic, PoolType& pool)`
    - Stores references to the socket descriptor, pipeline logic, and memory pool; zero-initializes `struct mmsghdr msgs_[32]` and binds each entry to `struct iovec iovs_[32]` (`msg_iovlen = 1`).
  - **`SLAB_HOT void poll() noexcept`**
    - Allocates up to 32 `EventType*` buffers from `pool_` (preferring `pool_.make_batch(batch, 32)` if available, otherwise falling back to `pool_.make_raw()`).
    - Maps each buffer (`sizeof(EventType)`) into `iovs_` and invokes `::recvmmsg(fd_, msgs_, static_cast<unsigned int>(allocated), MSG_DONTWAIT, nullptr)`.
    - For each received datagram (`i < received`), calls `logic_.on_raw_frame(batch[i], msgs_[i].msg_len)` and increments `drop_count_` on `false`.
    - Releases all `allocated` buffers back to `pool_` via `pool_.release_batch(batch, allocated)` (if available) or `pool_.release(batch[i])`.
  - **`[[nodiscard]] uint64_t get_drops() const noexcept`** — Returns the cumulative `drop_count_`.

## 3. Integration & Constraints
- **Alignment & False Sharing:** Both `socket_ingress` and `drop_count_` are `alignas(64)` to isolate cache-line writes on the polling core.
- **Fixed Batch Cap:** Hardcoded internal `msgs_[32]` and `iovs_[32]` arrays cap each `poll()` at 32 frames.
- **Buffer Ownership:** All `allocated` slots are unconditionally returned to `pool_` before `poll()` returns; `logic_.on_raw_frame` must not retain pointers past the callback.
- **Dependencies:** [`include/slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp), [`include/slabflux/core/pool.hpp`](../../../include/slabflux/core/pool.hpp).
