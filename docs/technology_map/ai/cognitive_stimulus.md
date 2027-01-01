# SlabFlux AI: Cognitive Stimulus ([`cognitive_stimulus.hpp`](../../../include/slabflux/ai/cognitive_stimulus.hpp))

## 1. Architectural Overview
Namespace: `slabflux::ai`

`cognitive_stimulus` is the foundational, fixed-size payload that triggers `deterministic_ai_core`. Passing variable-sized objects, `std::vector` payloads, or unaligned small structs into a high-frequency inference loop introduces heap allocation jitter, cache-line straddling, and poor hardware prefetcher utilization; when multiple threads or lock-free ring buffers exchange small, unpadded structs, adjacent slots share 64-byte L1 cache lines, causing false sharing and stalling AVX-512 loads.

To eliminate those bottlenecks, `cognitive_stimulus` encapsulates an inbound semantic event (such as a market price anomaly or an object-detection token) into a 64-byte-aligned, 1024-byte-padded structure suitable for AVX-512 ingestion and zero-allocation ring-buffer transport. Upstream ingress components (such as `cognitive_synapse`) pack discrete semantic tokens, confidence scores, and sequence numbers into `cognitive_stimulus` instances and transport them through pre-allocated, lock-free ring buffers (`mpmc_pool`, `retransmission_buffer`) to downstream `deterministic_ai_core` consumers whenever an event must cross thread or ring-buffer boundaries without heap allocation or cache-line contention.

Because the stimulus is utilized inside static lock-free ring buffers (`mpmc_pool`, `retransmission_buffer`), it provides a zero-overhead `constexpr` default constructor. This allows the system to pre-allocate millions of slots in huge pages at boot time without invoking kernel allocation loops.

## 2. Data Structures, Memory Layout & Alignment

### `struct alignas(64) cognitive_stimulus`
Aligned to a 64-byte L1 cache-line boundary and explicitly padded to exactly **1024 bytes** (16 × 64-byte cache lines) for L2 cache-line batching:

| Offset | Type | Field | Size (bytes) | Purpose |
| :--- | :--- | :--- | :--- | :--- |
| `0` | `uint32_t` | `raw_token` | 4 | Inbound discrete semantic token identifier |
| `4` | `float` | `confidence` | 4 | Normalized confidence score associated with `raw_token` |
| `8` | `uint64_t` | `source_lsn` | 8 | Originating Logical Sequence Number (`0` by default) |
| `16` | `uint32_t` | `_pad` | 4 | Explicit padding to enforce strict 64-bit instruction bounds |
| `20` | `uint8_t[1004]` | `_tensor_pad` | 1004 | Trailing padding to reach the 1024-byte L2 batch boundary |

- **Why 1024 Bytes?** In high-speed data planes, processing tiny structs individually fails to utilize L2 cache streaming capabilities. Scaling the payload to exactly 16 cache lines (1024 bytes) allows the hardware prefetcher to stream data blocks in optimal burst sizes, enabling clean hardware chunking when feeding `moe_spark` parameter updates.
- **Compile-Time Invariant:**
  ```cpp
  static_assert(sizeof(cognitive_stimulus) % 64 == 0,
      "Cognitive Stimulus must seamlessly tile into physical L1 cache lines.");
  ```
  Ensures the layout matches AVX-512 register pressure limits and tiles into physical L1 cache lines without straddling boundaries.

## 3. Algorithms, Concurrency & Invariants
- **Value-Type Semantics:** `cognitive_stimulus` is a plain, non-atomic payload type; thread-safety and visibility are governed by the enclosing lock-free ring buffer (`mpmc_pool`, `retransmission_buffer`) rather than internal atomics.
- **Construction Trade-off:**
  - The default `constexpr` constructor zero-initializes all fields including `_tensor_pad`.
  - The parameterized `(uint32_t token, float conf)` constructor initializes `raw_token`, `confidence`, `source_lsn(0)`, and `_pad(0)` while leaving `_tensor_pad` uninitialized to avoid a 1004-byte zero-fill on the hot path.

## 4. Public API & Signatures
```cpp
namespace slabflux::ai {

struct alignas(64) cognitive_stimulus {
    uint32_t raw_token;
    float confidence;
    uint64_t source_lsn;
    uint32_t _pad;
    uint8_t _tensor_pad[1004];

    constexpr cognitive_stimulus() noexcept;
    cognitive_stimulus(uint32_t token, float conf);
};

} // namespace slabflux::ai
```
- `constexpr cognitive_stimulus() noexcept`: Zero-initializes all members (`raw_token = 0`, `confidence = 0.0f`, `source_lsn = 0`, `_pad = 0`, `_tensor_pad = {0}`). Suitable for static / `constexpr` / huge-page pre-allocation.
- `cognitive_stimulus(uint32_t token, float conf)`: Constructs a stimulus with `raw_token = token`, `confidence = conf`, `source_lsn = 0`, and `_pad = 0`.

## 5. Internal Dependencies
- [`slabflux/core/pipeline.hpp`](../../../include/slabflux/core/pipeline.hpp)
