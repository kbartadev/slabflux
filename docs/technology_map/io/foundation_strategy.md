# Foundation: strategy.hpp

**Header:** [`include/slabflux/io/strategy.hpp`](../../../include/slabflux/io/strategy.hpp)

## 1. Theoretical & Hardware Foundation

Separating I/O transport selection from domain logic allows the engine to target different kernel/hardware mediation boundaries without altering core state-machine semantics. Depending on deployment privilege, NIC driver support, and latency targets, packet ingestion and egress can either leverage Linux's asynchronous ring-buffer interface (`io_uring` with `SQPOLL` and `DEFER_TASKRUN`) or bypass the kernel network stack entirely via `AF_XDP` zero-copy UMEM DMA rings.

## 2. Grounding in Codebase

- **Header:** [`include/slabflux/io/strategy.hpp`](../../../include/slabflux/io/strategy.hpp)
- **Namespace:** `slabflux::io`
- **Primary Symbol:** `enum class io_backend`
- **Enumerators:**
  - `io_uring_kernel` — Linux `io_uring` backend (`SQPOLL + DEFER_TASKRUN`) for high-throughput kernel-assisted asynchronous I/O.
  - `af_xdp_bypass` — `AF_XDP` zero-copy (`UMEM`) backend for lowest-latency kernel bypass via hardware NIC DMA.

## 3. References

1. **Fowler, M.** (2005). *Event Sourcing*. (Determinism through strict chronologically ordered state mutations).
2. **LMAX Exchange**. (2011). *The LMAX Architecture*. (Mechanical sympathy and logic/I/O separation).
