# SlabFlux PLATFORM: Fabric ([`slabflux/platform/fabric.hpp`](../../../include/slabflux/platform/fabric.hpp))

## 1. Architectural Overview
Transmitting inter-node state deltas through the standard OS kernel network stack involves syscall overhead, socket buffer copies, and L3 cache pollution, which degrade tail latency in low-latency cluster broadcasts.

`fabric` (`slabflux::platform`) provides a kernel-bypass inter-node broadcast interface targeting Memory-Mapped I/O (MMIO) PCIe NIC Base Address Registers (BARs). Using non-temporal AVX2 streaming stores (`_mm256_stream_si256`), store fencing (`_mm_sfence()`), and cache-line write-back (`_mm_clwb`) on the NIC doorbell register, `broadcast_delta` pushes 32-byte (256-bit) payloads directly to the NIC transmit ring and rings the hardware doorbell without polluting the L3 CPU cache.

## 2. Data Structures & Memory Layout

### `struct fabric_header`
| Member | Type | Purpose |
| :--- | :--- | :--- |
| `global_lsn` | `uint64_t` | Cluster-wide log sequence number |
| `source_node` | `uint16_t` | Originating node identifier |
| `message_type` | `uint16_t` | Message discriminator |

### `class fabric`
| Member | Type | Default | Purpose |
| :--- | :--- | :--- | :--- |
| `nic_tx_doorbell_` | `void*` | `nullptr` | MMIO pointer to the PCIe NIC Doorbell Register |
| `nic_tx_ring_` | `void*` | `nullptr` | MMIO pointer to the NIC transmit ring buffer |

## 3. Algorithms & Invariants
- **Direct-to-NIC Broadcast (`broadcast_delta`)**:
  1. Guards against an unmapped ring with `if (SL_EXPECT_FALSE(!nic_tx_ring_)) return;`.
  2. Streams 32 bytes from `data` into `nic_tx_ring_` using `_mm256_stream_si256(static_cast<__m256i*>(nic_tx_ring_), _mm256_loadu_si256(static_cast<const __m256i*>(data)))`, bypassing L3 CPU cache. (`nic_tx_ring_` must be 32-byte aligned for `_mm256_stream_si256`.) Note: the `header` parameter is currently unused in the function body.
  3. Executes `_mm_sfence()` to ensure the non-temporal payload write is globally ordered before the doorbell write.
  4. Writes `1` to `*static_cast<volatile uint32_t*>(nic_tx_doorbell_)` and issues `_mm_clwb(nic_tx_doorbell_)`.
- **Receive Polling (`poll_next`)**: Currently a stub returning `nullptr`.

## 4. Public API & Signatures
```cpp
namespace slabflux::platform {

struct fabric_header {
    uint64_t global_lsn;
    uint16_t source_node;
    uint16_t message_type;
};

class fabric {
public:
    SLAB_HOT void broadcast_delta(const fabric_header& header, const void* data) noexcept;
    inline const fabric_header* poll_next() noexcept;
};

}
```

## 5. Internal Dependencies
- [`slabflux/core/slab_allocator.hpp`](../../../include/slabflux/core/slab_allocator.hpp)
- [`slabflux/sys/signal_shield.hpp`](../../../include/slabflux/sys/signal_shield.hpp)
