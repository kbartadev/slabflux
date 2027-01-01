# SlabFlux Sys: MSR Silencer ([`msr_silencer.hpp`](../../../include/slabflux/sys/msr_silencer.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** CPU hardware prefetchers speculatively pull adjacent cache lines into L1 and L2 caches; in deterministic ring-buffer and lock-free workloads, speculative prefetching can fetch contended neighboring lines, inducing false-sharing stalls and cache pollution.
- **What It Is For & Where It Fits:** Provides `is_supported()` and `silence_prefetchers(int cpu_id)` to disable L2 and DCU hardware/IP prefetchers (bits 0–3 of Intel `MSR_PREFETCH_CONTROL` `0x1A4`) on specific cores via `/dev/cpu/<id>/msr`. Engineers should use it during isolated core provisioning on dedicated low-latency hosts where predictable cache residency outweighs sequential prefetching.

## 1. Architectural Overview
Modern processors attempt to optimize general-purpose workloads via hardware prefetchers that speculatively pull memory lines into L1 and L2 caches. In deterministic, low-latency ring-buffer architectures, speculative prefetching can pull adjacent contended cache lines and induce false-sharing penalties or cache pollution.

The `msr_silencer` utility class in namespace `slabflux::sys` disables these hardware prefetchers on specific CPU cores by performing read-modify-write operations directly on Intel Model-Specific Register (MSR) `0x1A4` via the Linux `/dev/cpu/<id>/msr` interface.

## 2. Data Structures, Memory Layout & Alignment
`msr_silencer` is a stateless utility class with private compile-time constants:

- `static constexpr off_t MSR_PREFETCH_CONTROL = 0x1A4`: Intel MSR address for hardware prefetcher control.
- `static constexpr uint64_t DISABLE_PREFETCH_MASK = 0x0F`: Bitmask covering bits 0–3, which disable the L2 hardware prefetcher, L2 IP prefetcher, DCU hardware prefetcher, and DCU IP prefetcher.

## 3. Algorithms, Concurrency & Invariants
1. **Support & Permission Probing (`is_supported()`):**
   - Verifies that `/dev/cpu/0/msr` exists via `::access("/dev/cpu/0/msr", F_OK) == 0`.
   - Queries the calling thread's current CPU via `::sched_getcpu()` and checks write permission on `/dev/cpu/<cpu>/msr` via `::access(path, W_OK) == 0`.
2. **Prefetcher Disabling (`silence_prefetchers(int cpu_id)`):**
   - Opens `/dev/cpu/<cpu_id>/msr` with `O_RDWR | O_CLOEXEC`.
   - If `open()` fails (`fd < 0`), returns silently (`noexcept`).
   - Reads the current 64-bit MSR value at offset `MSR_PREFETCH_CONTROL` (`0x1A4`) using `::pread()`.
   - If the read returns `sizeof(uint64_t)` bytes, sets bits 0–3 (`val |= DISABLE_PREFETCH_MASK`) and writes the updated 64-bit value back with `::pwrite()`.
   - Closes `fd`.

Both methods are `noexcept` and fail silently if MSR access is unavailable or unprivileged.

## 4. Public API & Signatures
- `static bool msr_silencer::is_supported() noexcept`: Returns `true` if `/dev/cpu/0/msr` exists and the current CPU's MSR device is writable.
- `static void msr_silencer::silence_prefetchers(int cpu_id) noexcept`: Disables bits 0–3 of `MSR_PREFETCH_CONTROL` (`0x1A4`) on `cpu_id`.
