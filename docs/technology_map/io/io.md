# SlabFlux I/O: Architecture & Components (`slabflux/io/`)

## 1. Architectural Overview
Standard OS networking and disk I/O paths (`epoll`, `recv`/`send`, buffered `read`/`write`, mutex-guarded queues) incur per-operation syscall transitions, kernel-to-user buffer copies, heap allocations, and cross-core lock or cache-line contention that dominate tail latency and starve compute cores at high packet or event rates. As the transport and persistence boundary of SlabFlux, `slabflux/io/` (`namespace slabflux::io`) sits between external NIC, storage, or IPC endpoints and the internal compute core, exposing zero-copy, cache-aligned ingress, egress, duplex, journaling, and protocol-framing primitives. By decoupling compute cores from transport mechanics through lock-free SPSC rings (`egress_ring`), compile-time backend selection (`io_backend`), in-place infrastructure responders (`stack`), and durable journaling primitives, it allows upstream and downstream pipeline stages to exchange frames over zero-copy, zero-allocation hot paths tailored to the target environment.

- **Supported Backends (`strategy.hpp`):**
  - `io_backend::io_uring_kernel` — Linux `io_uring` (SQPOLL + DEFER_TASKRUN) for high-throughput asynchronous I/O.
  - `io_backend::af_xdp_bypass` — AF_XDP zero-copy (UMEM) via hardware NIC DMA.
  - Additional specialized backends in `include/slabflux/io/`: DPDK (`dpdk_ingress.hpp`, `dpdk_egress.hpp`, `dpdk_duplex.hpp`), Registered I/O (`rio_*.hpp`), Shared Memory (`shm_*.hpp`), POSIX sockets (`socket_*.hpp`), and bare-metal egress (`baremetal_egress.hpp`).

## 2. Data Structures & Memory Layout
### Backend Selection (`strategy.hpp`)
```cpp
enum class io_backend {
    io_uring_kernel,
    af_xdp_bypass
};
```

### Lock-Free SPSC Egress Ring (`egress.hpp`)
`template<typename T, uint32_t Capacity> class alignas(64) egress_ring`:
- Compile-time invariant: `static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of 2");`
- Cache-line-isolated shared indices: `alignas(64) std::atomic<uint64_t> tail_{0}` and `alignas(64) std::atomic<uint64_t> head_{0}`.
- Private core-local cached counters: `alignas(64) uint64_t cached_head_{0}` and `alignas(64) uint64_t cached_tail_{0}` to avoid cross-core cache-coherency traffic on every push/pop.
- External slab backing: `T* ring_` with `static constexpr uint64_t MASK = Capacity - 1`.

## 3. Algorithms & Invariants
- **Power-of-Two Ring Indexing:** `egress_ring` enforces power-of-two `Capacity` so slot wrap-around uses bitwise `& MASK` without integer division.
- **Zero-Allocation Hot Paths:** Rings operate over pre-allocated `slab_memory` pointers passed at construction.
- **In-Place Infrastructure Responder (`stack.hpp`):** `slabflux::io::stack::handle_infrastructure_traffic(const void* frame, void* tx_buffer)` inspects Ethernet type fields directly at packet offsets (`p + 12`, `p + 20`) and constructs ARP replies in-place in `tx_buffer` without dynamic allocation.
- **Durable Journaling:** `durable_journal.hpp`, `durable_ring_journal.hpp`, `io_uring_durable_journal.hpp`, and `mirrored_journal.hpp` provide append/ring persistence primitives.

## 4. Public API & Usage
Key entry points in `namespace slabflux::io`:
- `enum class io_backend` ([`strategy.hpp`](../../../include/slabflux/io/strategy.hpp))
- `template<typename T, uint32_t Capacity> class egress_ring` ([`egress.hpp`](../../../include/slabflux/io/egress.hpp))
- `class stack` (`handle_infrastructure_traffic`) ([`stack.hpp`](../../../include/slabflux/io/stack.hpp))

### Usage Example
```cpp
#include "slabflux/io/strategy.hpp"
#include "slabflux/io/egress.hpp"

constexpr slabflux::io::io_backend active_backend = slabflux::io::io_backend::af_xdp_bypass;
// egress_ring<Frame, 1024> ring(preallocated_slab_ptr);
```

## 5. Headers & Related Docs
- **Core I/O Headers:**
  - [`include/slabflux/io/strategy.hpp`](../../../include/slabflux/io/strategy.hpp)
  - [`include/slabflux/io/egress.hpp`](../../../include/slabflux/io/egress.hpp)
  - [`include/slabflux/io/stack.hpp`](../../../include/slabflux/io/stack.hpp)
  - [`include/slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp)
  - [`include/slabflux/io/dpdk_ingress.hpp`](../../../include/slabflux/io/dpdk_ingress.hpp)
  - [`include/slabflux/io/uring_ingress.hpp`](../../../include/slabflux/io/uring_ingress.hpp)
  - [`include/slabflux/io/shm_ingress.hpp`](../../../include/slabflux/io/shm_ingress.hpp)
  - [`include/slabflux/io/durable_journal.hpp`](../../../include/slabflux/io/durable_journal.hpp)
  - [`include/slabflux/io/simd_parser.hpp`](../../../include/slabflux/io/simd_parser.hpp)
- **Related Docs:**
  - [I/O Buffer Flush](./buffer_flush.md)
  - [AF_XDP Ingress](./af_xdp_ingress.md)
  - [Baremetal Egress](./baremetal_egress.md)
