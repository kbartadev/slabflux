# SlabFlux Core: Strategy Primitive ([`slabflux/io/strategy.hpp`](../../../include/slabflux/io/strategy.hpp))

## 1. Architectural Overview
Using untyped booleans or raw integer flags to select between kernel-assisted and kernel-bypass I/O transports is error-prone and obscures compile-time or initialization-time configuration.

`slabflux::io::strategy.hpp` defines `enum class io_backend` (`io_uring_kernel` and `af_xdp_bypass`), the strongly typed backend-selection primitive used to configure whether a SlabFlux Nexus instance binds to Linux `io_uring` (`SQPOLL` + `DEFER_TASKRUN`) or `AF_XDP` Zero-Copy (`UMEM`).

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
