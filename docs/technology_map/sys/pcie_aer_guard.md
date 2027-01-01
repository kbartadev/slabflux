# SlabFlux Sys: PCIe AER Guard ([`pcie_aer_guard.hpp`](../../../include/slabflux/sys/pcie_aer_guard.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Polling multiple sysfs attributes or issuing repeated PCIe config-space reads incurs unnecessary kernel transitions, while undetected PCIe bus or link errors can cause silent DMA drops or I/O stalls on NICs and NVMe devices.
- **What It Is For & Where It Fits:** Captures a device's 4 KB PCIe Extended Configuration Space (`/sys/bus/pci/devices/.../config`) in a single `pread()` into a cache-aligned stack buffer and walks the Extended Capability linked list in user space to inspect the AER (`0x0001`) status register. Engineers should use `is_bus_healthy()` in hardware-integrity checks or supervisory health loops for PCIe-attached I/O devices.

## 1. Architectural Overview
The `pcie_aer_guard` utility class in namespace `slabflux::sys` monitors PCIe bus health by inspecting PCIe Advanced Error Reporting (AER) capability registers directly from a device's Extended Configuration Space (e.g., `/sys/bus/pci/devices/.../config`).

To minimize kernel transition overhead, it performs a single bulk `pread()` of the 4 KB Extended Configuration Space into a cache-aligned stack buffer and walks the PCIe Extended Capability linked list entirely in user space.

## 2. Data Structures, Memory Layout & Alignment
`pcie_aer_guard` is a stateless utility class with no member fields. Inside `is_bus_healthy()`:

- `alignas(64) uint8_t pci_config_space[4096]`: Stack-allocated 4 KB buffer aligned to a 64-byte cache line, holding the full PCIe Extended Configuration Space snapshot.

## 3. Algorithms, Concurrency & Invariants
`is_bus_healthy(const char* device_path)` executes the following sequence:

1. **Device Open (Fail-Open):** Opens `device_path` with `O_RDONLY | O_CLOEXEC`. If `open()` fails (`fd < 0`), it returns `true` so non-privileged test environments are not blocked.
2. **Bulk ECAM Snapshot:** Reads up to 4096 bytes at offset `0` via `::pread()`, then immediately closes `fd`. If fewer than `0x100` (256) bytes are read, it returns `true`.
3. **Extended Capability Traversal:** Starts at `aer_offset = 0x100` (the mandatory start of PCIe Extended Capabilities) and loops while `aer_offset != 0 && aer_offset < (4096 - 0x14)`:
   - Reads the 32-bit capability header at `&pci_config_space[aer_offset]`.
   - Checks if the Capability ID (`header & 0xFFFF`) equals `0x0001` (PCIe AER).
   - If matched, reads the 32-bit status word at `aer_offset + 0x10` and returns `status == 0` (`true` if clean, `false` if error bits are set).
   - Otherwise advances to the next capability pointer via `(header >> 20) & 0xFFF`.
4. **Fallback:** If the AER capability is not present in the capability list, returns `true`.

Because all state is local to the stack frame, `is_bus_healthy()` is thread-safe and reentrant.

## 4. Public API & Signatures
- `static bool pcie_aer_guard::is_bus_healthy(const char* device_path)`: Reads the PCIe configuration space at `device_path` and checks the AER status register; returns `true` if healthy, unsupported, or inaccessible, and `false` if AER error bits are non-zero.
