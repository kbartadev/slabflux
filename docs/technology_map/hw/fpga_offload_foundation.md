# Foundation: FPGA SmartNIC Offload ([`slabflux/hw/fpga_offload.hpp`](../../../include/slabflux/hw/fpga_offload.hpp))

## 1. Theoretical & Hardware Foundation
In ultra-low-latency packet processing, offloading deterministic pre-processing tasks to programmable SmartNIC/FPGA silicon reduces host CPU cycle consumption and PCIe bus traffic before frames reach host memory:

- **Pre-PCIe Checksum Offload**: Validating frame integrity (such as packet/protocol checksums) on the ingress NIC or FPGA allows corrupted frames to be dropped at the transceiver boundary rather than traversing the PCIe root complex and polluting host L3/L1 caches.
- **Hardware Causal Sequencing**: Assigning monotonic sequence numbers in hardware near the MAC/PHY layer establishes a deterministic ingress ordering prior to DMA into host ring buffers, decoupling wire arrival order from downstream software thread scheduling.
- **MMIO Control Plane**: Host-to-FPGA control interfaces typically map device control and status registers into host virtual address space via PCIe Base Address Registers (BARs) for low-overhead register reads/writes.

## 2. Grounding in Codebase
- **Header**: [`include/slabflux/hw/fpga_offload.hpp`](../../../include/slabflux/hw/fpga_offload.hpp)
- **Namespace**: `slabflux::hw`
- **Verified Symbols**:
  - `struct offload_stats`: Telemetry counters tracking `uint64_t dropped_bad_checksums` and `uint64_t hardware_sequenced_events`.
  - `class fpga_bridge`: Currently a stub/interface placeholder intended for direct MMIO register access to a SmartNIC/FPGA ingress controller (no MMIO BAR mapping, CRC32 intrinsics, or software fallback logic is implemented in this header).

## 3. References
1. **Caulfield, A. M., et al.** (2016). *A cloud-scale acceleration architecture*. IEEE/ACM International Symposium on Microarchitecture (MICRO).
2. **Firestone, D., et al.** (2018). *Azure Accelerated Networking: SmartNICs in the Public Cloud*. NSDI.
3. **Varghese, G.** (2004). *Network Algorithmics*. Morgan Kaufmann.
