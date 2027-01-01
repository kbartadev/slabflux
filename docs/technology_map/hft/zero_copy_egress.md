# SlabFlux HFT: Zero Copy Egress ([`slabflux/hft/zero_copy_egress.hpp`](../../../include/slabflux/hft/zero_copy_egress.hpp))

## Background & Purpose

- **Why It Exists (The Problem):** Standard outbound network paths format messages with `snprintf` or `std::format`, allocate temporary buffers, and invoke blocking or copying `send()` syscalls—introducing division-heavy integer formatting, heap jitter, and kernel socket-buffer copies. Furthermore, mutating a response buffer in L1 cache without explicit cache-line write-back can force the NIC to stall on PCIe cache-snoop cycles during DMA.
- **What It Is For & Where It Fits:** Provides SlabFlux's low-latency TCP/network egress path for inline CQE-loop dispatch and replication (used by components such as [`network_replicator.hpp`](../../../include/slabflux/net/network_replicator.hpp), [`networked_replicator.hpp`](../../../include/slabflux/net/networked_replicator.hpp), and [`cognitive_synapse.hpp`](../../../include/slabflux/hft/cognitive_synapse.hpp)). Upstream handlers pass a 64-byte-aligned `prebaked_response` template and a 4-digit dynamic integer into `egress_engine::fire_response()`, which patches the ASCII digits in-place via reciprocal multiplication, issues `_mm_clwb` for DMA coherency, and queues an `io_uring_prep_send_zc` SQE. Use this component on single-threaded `io_uring` egress loops where fixed-layout responses must be sent without allocation or kernel copies.

## 1. Architectural Overview
Namespace: `slabflux::hft`

`zero_copy_egress.hpp` provides the low-latency TCP egress path for SlabFlux's `matrix_nexus` pipeline (specifically embedded in Phase 3, Bulk Inline, inside the CQE reader loop). It eliminates dynamic heap allocations, `snprintf`-style formatting overhead, and kernel `send()` copies by combining:
- A 64-byte cache-line-aligned, fixed-size template buffer (`prebaked_response`).
- A branchless, register-packed 4-digit ASCII patcher (`fast_patcher`) that mutates only the dynamic field in L1 cache.
- Cache-line write-back (`_mm_clwb`) to ensure PCIe DMA visibility for the NIC without invalidating the line.
- `io_uring` zero-copy submission queue preparation (`io_uring_prep_send_zc`) in fire-and-forget mode.

## 2. Data Structures, Memory Layout & Alignment

### `IoBufferConvertible` Concept
```cpp
template <typename T>
concept IoBufferConvertible = std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T> &&
                              requires(const T& obj) {
                                  { static_cast<std::span<const std::byte>>(obj) } -> std::same_as<std::span<const std::byte>>;
                              };
```
Enforces trivial copyability and standard layout for direct memory access and bit-perfect kernel/NIC DMA interactions, along with explicit or implicit conversion to `std::span<const std::byte>`.

### `struct alignas(64) prebaked_response`
A 64-byte L1 cache-line–aligned, pre-written network response template:
- `char buffer[128]`: Fixed-size pre-baked response payload (intentionally fixed-size to avoid branching on send).
- `uint32_t length`: Active byte length of the response within `buffer`.
- `uint32_t patch_offset_1`: Byte offset into `buffer` where the 4-digit dynamic ASCII value is patched.

Total unpadded payload is `136` bytes (`128 + 4 + 4`), padded by `alignas(64)` to `192` bytes (3 cache lines).

### `struct fast_patcher`
Stateless utility struct hosting `patch_4_digits` for 4-digit ASCII injection.

### `struct egress_engine`
Stateless utility struct hosting `fire_response` for inline CQE-loop egress submission.

## 3. Algorithms, Concurrency & Invariants
1. **Reciprocal Multiplication & Bit-Fusion (`fast_patcher::patch_4_digits`)**:
   - Extracts 4 decimal digits (`d0`–`d3`) from `value` using fixed-point reciprocal multiplication (`8389 >> 23` for `/ 1000`, `5243 >> 19` for `/ 100`, `6554 >> 16` for `/ 10`), bypassing the hardware divider unit for constant-time extraction.
   - Packs the 4 ASCII digits (`+ 0x30`) into a single 32-bit GPR value (`d0 | (d1 << 8) | (d2 << 16) | (d3 << 24)`) and writes them via `__builtin_memcpy(dest, &res, 4)`, lowering write-buffer pressure to a single 32-bit store.
2. **DMA Cache Coherency (`_mm_clwb`)**:
   - Immediately after patching `resp.buffer + resp.patch_offset_1` in L1 cache, `_mm_clwb` writes back the dirty cache line to main memory so the NIC does not stall on a PCIe cache-snoop when fetching the buffer.
3. **Zero-Copy `io_uring` Submission (`egress_engine::fire_response`)**:
   - Reads `sq_tail = ring->sq.sqe_tail` and `sq_mask = *ring->sq.kring_mask` to index `&ring->sq.sqes[sq_tail & sq_mask]`.
   - Prepares a zero-copy send SQE via `io_uring_prep_send_zc(sqe, client_fd, data_to_send.data(), data_to_send.size(), MSG_NOSIGNAL, 0)` with `sqe->user_data = 0` (fire-and-forget).
   - **File Descriptor Invariant**: `client_fd` is a raw socket FD rather than a registered `io_uring` file index, so `IOSQE_FIXED_FILE` is intentionally omitted to prevent silent `-EBADF` drops.
   - **Batch Tail Advance**: `fire_response` does not advance `ring->sq.sqe_tail`; the Nexus Node performs the tail advance at the end of the batch.
   - **Thread Safety**: Assumes single-threaded ownership of the `io_uring` submission queue and the `ResponseType` instance within the Nexus Node loop.

## 4. Public API & Signatures
- `template <typename T> concept IoBufferConvertible`
- `struct alignas(64) prebaked_response`:
  - `operator std::span<const std::byte>() const noexcept` — returns a `std::span<const std::byte>` covering `length` bytes of `buffer`.
- `struct fast_patcher`:
  - `SLAB_FORCE_INLINE static void patch_4_digits(char* dest, uint32_t value) noexcept` — formats a 4-digit unsigned integer into 4 ASCII bytes at `dest`.
- `struct egress_engine`:
  - `template <IoBufferConvertible ResponseType> SLAB_FORCE_INLINE static void fire_response(io_uring* ring, int client_fd, ResponseType& resp, uint32_t dynamic_value) noexcept` — patches `resp` at `patch_offset_1`, flushes the modified cache line with `_mm_clwb`, and populates an `io_uring_prep_send_zc` SQE.

## 5. Internal Dependencies
- [`slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
