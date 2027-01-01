# SLABFLUX OS Platform Technology Map: Index

## Why This Subsystem Exists
Low-latency nodes require direct access to virtual memory mapping, physical page locking, non-blocking sockets, thread synchronization, and hardware-accelerated ingress/egress primitives without scattering platform-specific `#ifdef` logic or heavy kernel abstractions throughout core business logic. The Platform subsystem provides a thin, zero-overhead abstraction over OS syscalls and bare-metal hardware interfaces.

## How It Fits Into SlabFlux
The Platform subsystem forms the bare-metal substrate beneath the Runtime, RTE, and Networking layers. It normalizes POSIX/Linux and Windows OS primitives (`slabflux::os`), accelerates raw ingress boundary framing (`external_bridge`), supports Intel TSX speculative execution (`speculative_consensus`), and exposes direct-to-NIC MMIO broadcast (`fabric`).

## 1. Baremetal Substrate
- [Blueprint: OS Integration](./blueprint_os.md) — Quick-reference for `os.hpp` cross-platform memory mapping, socket types, C++20 futex wrappers, network namespace isolation, and HugePage detection.
- [Foundation: OS Integration](./foundation_os.md) — Theoretical and hardware rationale for inline virtual memory locking, HugePage querying, user-space atomic wait/wake, and `CLONE_NEWNET` isolation.

## 2. Components & Additional References
- [OS Docs](./os.md) — Detailed API and behavior specification for `slabflux::os` POSIX/Windows shims, non-blocking socket helpers, and Linux network namespace isolation.

## Source-Aligned Header Docs
- [External Bridge Docs](./external_bridge.md) — Stateless AVX2-accelerated ingress scanner (`external_bridge`) that locates the 4-byte `[0xAA, 0xBB, 0xCC, 0xDD]` protocol delimiter in 32-byte chunks.
- [Speculative Consensus Docs](./speculative_consensus.md) — Intel TSX RTM (`_xbegin`/`_xend`/`_xabort`) wrapper (`speculative_consensus`) for optimistic L1-tracked execution with cache-line-aligned fallback lock coordination.

## Additional Components
- [Fabric Docs](./fabric.md) — Kernel-bypass PCIe NIC MMIO broadcaster (`fabric`) using non-temporal AVX2 streaming stores (`_mm256_stream_si256`), `_mm_sfence`, and `_mm_clwb` doorbell writes.
