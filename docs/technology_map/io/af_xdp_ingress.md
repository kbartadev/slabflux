# SlabFlux I/O: AF_XDP Ingress ([`slabflux/io/af_xdp_ingress.hpp`](../../../include/slabflux/io/af_xdp_ingress.hpp))

## 1. Architectural Overview
Namespace: `slabflux::io`

Standard POSIX socket reception (`read()`, `recvfrom()`) traverses the Linux kernel network stack, incurring per-packet `sk_buff` allocations, Netfilter/iptables processing, interrupt overhead, and kernel-to-user-space copies that introduce microsecond-to-millisecond latency jitter.

`af_xdp_ingress` binds a user-space `AF_XDP` socket directly to a NIC receive queue over a shared, pinned UMEM region (`SovereignUmemProvider`). It polls the RX ring (`poll_rx()`), dissects and filters incoming frames, and pushes zero-copy `xdp_frame_ptr` handles into a downstream `spsc_ring_conduit` for the compute core, recycling UMEM frames back to the Fill Ring via `xdp_frame_deleter` / `recycle_frame()`.

- **Execution & Memory Contract:** Zero per-packet heap allocation and zero payload copies; frames remain in pre-pinned UMEM from NIC DMA through compute consumption until returned to the Fill Ring.
- **Platform & Concurrency Model:** Linux-only (`AF_XDP` / `libxdp`). Single ingress polling thread per NIC RX queue handing off ownership over a 1:1 `spsc_ring_conduit`.

## 2. Zero-Copy Kernel-Bypass Architecture

### UMEM Memory Mapping
The module maps a contiguous block of pinned memory (UMEM) shared between user space and the NIC:
1. The NIC DMA engine writes incoming Ethernet frames directly into UMEM slots provided via the Fill Ring.
2. An XDP program redirects matching frames to the `AF_XDP` RX Ring.
3. The ingress thread polls the user-space RX Ring without per-packet `read()` or `recvfrom()` syscalls.

### Software Prefetching
Because RX ring descriptors expose upcoming packet addresses ahead of dissection, the ingress loop issues `_MM_HINT_T0` software prefetches on subsequent frame headers to overlap memory fetch latency with current-frame processing.

## 3. In-Line Protocol Dissection & Handoff
- **Header Dissection:** MAC, IPv4, and UDP headers are inspected in place using SIMD-assisted scanners and bounded byte views over the pinned UMEM frame.
- **Wait-Free Handoff:** Accepted `xdp_frame_ptr` handles are pushed into a downstream `spsc_ring_conduit`. When the compute consumer finishes processing a frame, `xdp_frame_deleter` recycles the UMEM address back to the Fill Ring.
- **Edge Filtering:** Because `AF_XDP` bypasses `iptables`, invalid IP headers, bad checksums, or unrecognized ports are rejected at ingress and their UMEM frames are immediately recycled before entering the compute pipeline.

## 4. Public API & Symbols Reference
- `struct xdp_frame_deleter`
- `concept SovereignUmemProvider`
- `concept XdpFrame`
- `using xdp_frame_ptr`
- `bind_to_nic()`
- `recycle_frame()`
- `poll_rx()`

## 5. Internal Dependencies
- [`slabflux/io/xdp_shim.hpp`](../../../include/slabflux/io/xdp_shim.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
