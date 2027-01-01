# Blueprint: strategy.hpp

**Header:** [`include/slabflux/io/strategy.hpp`](../../../include/slabflux/io/strategy.hpp)

## 1. Architectural Role
Lightweight configuration header in `slabflux::io` that defines the selectable hardware/kernel interface backend for the Nexus I/O layer.

## 2. Core Components & API Quick-Reference
- **`enum class io_backend`**
  - `io_uring_kernel` — Linux `io_uring` (`SQPOLL + DEFER_TASKRUN` as documented) for general high-throughput I/O.
  - `af_xdp_bypass` — AF_XDP Zero-Copy (`UMEM`) for lowest-latency hardware NIC DMA kernel bypass.

## 3. Integration & Constraints
- **Zero Dependencies:** Pure C++ enum header with no external includes, runtime state, or alignment requirements.
- **Header:** [`include/slabflux/io/strategy.hpp`](../../../include/slabflux/io/strategy.hpp).
