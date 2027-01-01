# SlabFlux Core: Strategy Primitive ([`slabflux/io/strategy.hpp`](../../../include/slabflux/io/strategy.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Using untyped booleans or raw integer flags to select between kernel-assisted and kernel-bypass I/O transports is error-prone and obscures compile-time or initialization-time configuration.
- **What It Is For & Where It Fits:** `slabflux::io::strategy.hpp` defines `enum class io_backend` (`io_uring_kernel` and `af_xdp_bypass`), the strongly typed backend-selection primitive used to configure whether a SlabFlux Nexus instance binds to Linux `io_uring` (`SQPOLL` + `DEFER_TASKRUN`) or `AF_XDP` Zero-Copy (`UMEM`). Use it when parameterizing or initializing SlabFlux I/O components by transport backend.

## 1. Architectural Overview
`slabflux/io/strategy.hpp` defines the I/O backend selection primitive in `namespace slabflux::io`. It provides the strongly typed `io_backend` enumeration used to configure which kernel/hardware interface layer a SlabFlux Nexus instance binds to at initialization or compile time: either Linux `io_uring` kernel-assisted polling or `AF_XDP` zero-copy kernel bypass.

## 2. Data Structures, Memory Layout & Alignment
- **`enum class io_backend`** (in `namespace slabflux::io`):
  - `io_uring_kernel`: Selects Linux `io_uring` (`SQPOLL` + `DEFER_TASKRUN` configuration) for general high-throughput asynchronous I/O.
  - `af_xdp_bypass`: Selects `AF_XDP` Zero-Copy (`UMEM`) for lowest-latency hardware NIC DMA kernel bypass.

No classes, structs, alignment attributes, or compile-time `static_assert` constraints are defined in this header.

## 3. Algorithms, Concurrency & Invariants
This header contains only a pure scoped enumeration (`enum class io_backend`) with no runtime state, memory ordering, or execution logic.

## 4. Public API & Signatures
```cpp
namespace slabflux::io {
    enum class io_backend {
        io_uring_kernel,
        af_xdp_bypass
    };
}
```

## 5. Internal Dependencies
None.
