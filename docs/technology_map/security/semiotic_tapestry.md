# Foundation: Semiotic Tapestry ([`slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp))

> **Header status:** No `slabflux/security/semiotic_tapestry.hpp` header exists in `include/`. Both `semiotic_tapestry` and `panoptic_reticle` are implemented in [`include/slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp).

## Background & Purpose
- **Why It Exists (The Problem):** Recording anomalies from the hot path into ring buffers, log files, or kernel syscalls dirties L1/L2 cache lines, triggers cross-core MESI invalidations, and introduces non-deterministic tail-latency spikes.
- **What It Is For & Where It Fits:** Documents the concrete `semiotic_tapestry` and `panoptic_reticle` classes implemented in `kinetic_inscription.hpp`. `semiotic_tapestry` maps a W^X-sealed `RET` (`0xC3`) sled so hot-path callers (`rte::environment`, `server_ingress`, `egress_shield_wiring`, `simd_engine`, `workflow::state_machine`, `liveness_watchdog`, etc.) can `engrave_anomaly(error_code, lsn)` into the CPU's Last Branch Record (LBR) via a single indirect `CALL` with zero RAM writes, while `panoptic_reticle` harvests those LBR entries and verifies `mincore` / `.text` CRC32-C integrity out-of-band.

## 1. Architectural Overview
`semiotic_tapestry` and `panoptic_reticle` implement out-of-band, zero-memory-write anomaly telemetry ("Kinetic Inscription"). Instead of writing fault records to RAM or shared ring buffers—which would pollute CPU data caches and induce cross-core MESI invalidations—the hot-path thread encodes an 8-bit error code and a 24-bit Log Sequence Number (LSN) into an instruction pointer offset inside a dedicated virtual address range filled with x86-64 `RET` (`0xC3`) instructions. An indirect `CALL` into that range records the target RIP in the CPU's Last Branch Record (LBR) hardware registers and immediately returns. An isolated observer (`panoptic_reticle`) reads those LBR MSRs out-of-band from `/dev/cpu/<core>/msr`.

## 2. Data Structures & Memory Layout
- **`semiotic_tapestry` (`alignas(64)`)**:
  - `uint8_t* base_address_{nullptr}`: Base virtual address of the mapped `RET` sled.
  - `size_t tapestry_size_{0}`: Virtual size in bytes (default `0x100000000ULL`, 4 GiB).
  - Bit-layout constants: `LSN_MASK = 0xFFFFFF` (24-bit LSN) and `ERROR_SHIFT = 24` (8-bit error code), forming a 32-bit byte offset.
- **`panoptic_reticle`**:
  - `int msr_fd_{-1}`: File descriptor for `/dev/cpu/<target_cpu_core>/msr` opened `O_RDONLY`.
  - `const semiotic_tapestry& tapestry_`: Reference to the tapestry bounds used to validate harvested LBR targets.
  - `static constexpr off_t MSR_LASTBRANCH_0_TO_IP = 0x6C0`: LBR destination MSR offset.
  - `uint64_t expected_text_hash_{0}`, `const uint8_t* text_start_{nullptr}`, `size_t text_size_{0}`: Baseline CRC32-C state for executable text-segment integrity verification.
  - `std::atomic<bool> enabled_{true}`: Runtime toggle for environment integrity checks.

## 3. Algorithms & Invariants
- **Weaving (`semiotic_tapestry::weave`)**:
  - Maps `size_in_bytes` via `mmap` with `PROT_READ | PROT_WRITE | PROT_EXEC` and `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE` (throws `std::runtime_error` on `MAP_FAILED`).
  - Fills the entire mapping with `0xC3` (`RET`) via `__builtin_memset`, then seals the region with `mprotect(..., PROT_READ | PROT_EXEC)` to enforce W^X immutability.
  - The destructor releases the mapping via `munmap`.
- **Kinetic Inscription (`semiotic_tapestry::engrave_anomaly`)**:
  - Computes `offset = (static_cast<size_t>(error_code) << 24) | (lsn & 0xFFFFFF)` and `target_rip = base_address_ + offset`.
  - Executes `asm volatile("call *%0" : : "r"(target_rip) : "memory");`. The CPU records `target_rip` in the LBR MSR and immediately executes `RET` (`0xC3`), returning to the caller without touching data cache lines.
- **Out-of-Band Harvesting & Integrity (`panoptic_reticle`)**:
  - `harvest_anomaly` reads `uint64_t lbr_to_ip` via `pread(msr_fd_, &lbr_to_ip, sizeof(lbr_to_ip), 0x6C0)`. If `lbr_to_ip` falls within `[tapestry_.base(), tapestry_.base() + tapestry_.size())`, it decodes `out_error_code = offset >> 24` and `out_lsn = offset & 0xFFFFFF` and returns `true`.
  - `verify_environment_integrity(const void* pool_addr)` checks physical page residency via `::mincore` (detecting swapped pages) and validates the bound executable segment against `expected_text_hash_` using `_mm_crc32_u64`.
- **Verification**:
  - [`tests/semiotic_tapestry.cpp`](../../../tests/semiotic_tapestry.cpp) tests `weave()`, `engrave_anomaly(0x0D, 1)`, high-volume `0x51` NVMe saturation logging, and `0x0D` systemic memory degradation death-test scenarios (gated on `__builtin_cpu_supports("avx512f")`).

## 4. Public API & Usage
- `void semiotic_tapestry::weave(size_t size_in_bytes = 0x100000000ULL)`: Allocates, populates with `0xC3`, and `mprotect`-seals the tapestry.
- `void semiotic_tapestry::engrave_anomaly(uint8_t error_code, uint32_t lsn) const noexcept`: Engravings an `(error_code, lsn)` pair into the CPU LBR.
- `uint8_t* semiotic_tapestry::base() const noexcept` / `size_t size() const noexcept`: Returns mapping bounds.
- `panoptic_reticle(int target_cpu_core, const semiotic_tapestry& tapestry)`: Opens `/dev/cpu/<core>/msr` (requires `CAP_SYS_RAWIO`).
- `bool panoptic_reticle::harvest_anomaly(uint8_t& out_error_code, uint32_t& out_lsn) const noexcept`: Reads and decodes the latest LBR entry.
- `void panoptic_reticle::bind_executable_segment(const void* start, size_t size) noexcept`: Computes the baseline CRC32-C hash of a code segment.
- `bool panoptic_reticle::verify_environment_integrity(const void* pool_addr) const noexcept`: Verifies `mincore` residency and text-segment CRC32-C.
- `void panoptic_reticle::enable(bool state) noexcept`: Enables or disables integrity verification.

## 5. Linked Headers & Related Docs
- Headers:
  - [`slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp)
- Tests:
  - [`tests/semiotic_tapestry.cpp`](../../../tests/semiotic_tapestry.cpp)
- Related Docs:
  - [Security Index](security.index.md)
  - [Kinetic Inscription](kinetic_inscription.md)
  - [Panoptic Reticle Foundation](panoptic_reticle_foundation.md)
