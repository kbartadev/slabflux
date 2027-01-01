# Foundation: Panoptic Reticle ([`slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp))

## 1. Theoretical & Hardware Foundation
`kinetic_inscription.hpp` implements out-of-band anomaly telemetry and runtime integrity verification designed to avoid data-cache pollution on hot-path cores:

- **Kinetic Inscription via `semiotic_tapestry`:** Allocates a virtual memory region via `mmap` (`MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE`, default 4 GiB), fills every byte with the x86-64 `RET` opcode (`0xC3`), and seals it to `PROT_READ | PROT_EXEC` with `mprotect`. To record an anomaly without writing to RAM or invalidating cache lines, `engrave_anomaly(error_code, lsn)` computes a target instruction pointer `base_address_ + ((error_code << 24) | (lsn & 0xFFFFFF))` and executes an indirect `call *%0`, causing the CPU's Last Branch Record (LBR) hardware to capture the target IP while `0xC3` immediately returns control.
- **Out-of-Band Observation via `panoptic_reticle`:** Runs on a separate housekeeping core, opening `/dev/cpu/%d/msr` (`O_RDONLY`) to read `MSR_LASTBRANCH_0_TO_IP` (`0x6C0`) via `pread` and decode `(error_code, lsn)` whenever the recorded IP falls inside the `semiotic_tapestry` bounds.
- **Residency & Executable Integrity Verification:** `verify_environment_integrity(pool_addr)` uses `::mincore(..., 4096, &vec)` to verify that the target 4 KiB pool page remains physically resident (`vec & 1`), and recomputes a hardware CRC32 (`_mm_crc32_u64`) over the executable segment registered via `bind_executable_segment` to detect code mutation.

## 2. Grounding in Codebase
- **Header:** [`include/slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp)
- **Namespace:** `slabflux::security`
- **Verified Symbols & Invariants:**
  - `class alignas(64) semiotic_tapestry`:
    - `LSN_MASK = 0xFFFFFF`, `ERROR_SHIFT = 24`.
    - `weave(size_t size_in_bytes = 0x100000000ULL)`: Allocates `mmap` region, fills with `0xC3`, seals with `mprotect(..., PROT_READ | PROT_EXEC)`.
    - `engrave_anomaly(uint8_t error_code, uint32_t lsn) const`: Executes `asm volatile("call *%0" : : "r"(target_rip) : "memory")`.
    - `base()`, `size()`.
  - `class panoptic_reticle`:
    - `MSR_LASTBRANCH_0_TO_IP = 0x6C0`.
    - Constructor opens `/dev/cpu/%d/msr` with `O_RDONLY` (throws `std::runtime_error` on failure).
    - `enable(bool state)`, `bind_executable_segment(const void* start, size_t size)`, `harvest_anomaly(uint8_t& out_error_code, uint32_t& out_lsn) const`, `verify_environment_integrity(const void* pool_addr) const`, `compute_hardware_hash() const` (`_mm_crc32_u64`).

## 3. References
1. **Szefer, V.** (2019). *Survey of Microarchitectural Side and Covert Channels, Attacks, and Defenses*. Journal of Hardware and Systems Security.
2. **Intel Corporation**. *Intel 64 and IA-32 Architectures Software Developer’s Manual*. (Last Branch Record MSRs and Memory Management).
3. **Paxson, V., et al.** (2006). *W^X: Write XOR Execute*. OpenBSD architecture specifications.
