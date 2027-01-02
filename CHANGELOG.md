# Changelog

All notable changes to SlabFlux are documented in this file.

## [1.0.1] - 2027-01-02

Build, packaging, HFT stack, security hardening, zero-warning GCC 14 cleanliness, bare-metal benchmark, and full-suite (`2,201/2,201`, `0` skipped) release (44 commits since `v1.0.0`).

### HFT Market Stack & Examples
- Added zero-allocation L2/L3 `limit_order_book`, `pre_trade_risk`, ITCH 5.0, OUCH 4.2, FIX 4.4, MoldUDP64, SoupBinTCP codecs, drop-copy audit ledger, and HFT CI gate (`tests/hft/verify_hft_stack.cpp`).
- Added B05 bare-metal DPDK preflight script and 1M-cycle full HFT soak test (`p50=1.80 µs`, `p99=1.82 µs`, 0 post-ignition allocations).
- Added 10+ new runnable examples covering HFT/FIX/SIMD HTTP/hardware crypto, gaming, deterministic AI, distributed saga, industrial automation, cluster causal mesh, WAL layout, and a zero-alloc HTTP/1.1 keep-alive server (`273K req/s`, `3.65 µs` RTT loopback; 27/27 examples passing on GCC and Clang).

### Security, Hardware Integrity & Protocol Hardening
- Hardened userspace IPv4/IPv6 defragmenters (stale fragment expiry bypass, teardrop/4-tuple, IPv6 extension-header loop & `ext_len=255`, UDPv6 zero checksum), TCP flow engine & SYN cookies (Land attack, Martian, `IHL!=5`, RFC 5961 RST/SYN, CVE-2019-11479 MSS floor, RFC 7323 wscale, option `len=0` DoS, blind ACK / CWND wrap, PAWS/SACK, CVE-2016-5696, CVE-2003-0001, Slowloris), QUIC (`CID>20` stack overflow, jumbo packet overflow, tag length underflows), TLS 1.3 ClientHello bounds, HTTP/2 header bounds, HPACK integer overflow (CVE-2016-1581), OOO matrix bounds, NACK squelch overflow, and retransmission Seqlock ordering.
- Implemented live `/proc/self/maps` W^X (`rwx`) mapping detection in `panoptic_reticle` ignition (`kinetic_inscription.hpp`) and added AMD Zen PMU `LsSmiRx` (`PERF_TYPE_RAW`, `0x2B`) hardware SMI counter support in `smi_monitor.hpp` alongside Intel `MSR_SMI_COUNT` (`0x34`).
- Added network exploit regression suite (`tests/net/verify_net_exploits.cpp`), real DPDK mbuf OOO matrix exploit tests, coverage-guided libFuzzer targets (`3.05M` ASan+UBSan runs clean), and `docs/SECURITY_HARDENING.md`.

### Runtime Environment, `io_uring`, Performance & Benchmarks
- Fixed `active_environment::run_compute()` graceful-halt hang by replacing blocking `spsc_conduit::pop()` calls with non-blocking `try_pop()` in `event_arbiter::poll_next()` and `environment.hpp`.
- Fixed `/slabflux_retrans_cache` SHM ignition (`fstat`/`ftruncate`, unlocked `MAP_SHARED` fallback under `RLIMIT_MEMLOCK`, `::close(shm_fd)`, and `::munmap()` cleanup), Linux `io_uring` SQ/CQ (`32768`/`65536`) and `PBUF_RING` (`32768`) ceiling clamping, and mutually exclusive `IORING_SETUP_SQPOLL` / `DEFER_TASKRUN` flag fallback in `server_ingress.hpp` and `fused_nexus_node.hpp`.
- Optimized AVX-512 HTTP/1.1 parser to drain multiple headers per 64 B load (`+3.4–6.2%` across all request sizes) and added the B04 4-core pipelined-16 HTTP/1.1 server benchmark (`18.94M req/s` loopback).
- Fixed `uring_ingress_xdp::bind_to_nic()` AF_XDP Fill Ring priming + `DATA_OFFSET` headroom, `BM_Real_AF_XDP_Duplex` UMEM partitioning/echo loop, and silenced `libbpf`/`libxdp` ELF stderr warnings.
- Fixed `uring_ingress` (`uring_ingress.hpp`): dropped invalid `IORING_SETUP_SQPOLL | IORING_SETUP_COOP_TASKRUN`, guarded `prime_multishot_receive()` against `socket_fd_ < 0`, removed duplicate `submit()`, and added an inline `io_uring_cq_ready(&ring) == 0` idle-poll fast path (`10.50` cycles/poll).
- Fixed `SCHED_FIFO` prio-99 oversubscription deadlocks under `sudo`, `BM_Write_Path_NT` calibration stalls on Zen 5, `network_conduit` RX inflight bounding, `shared_state_slab::destroy()` (`numa_free`), `numerical_sanitizer` correction application, and `NetworkStackAudit.HeaderParserLatency` amortized timing.
- Added `BM_AES128_GCM_KeyTable_*` cases to `security_crypto_bench.cpp` (`27.28–27.58 GiB/s` @ 16 KiB), regenerated 46 bare-metal JSON artifacts in `benchmarks/results/2027-01-02/`, and synchronized `README.md` and `benchmarks/INDEX.md`.

### Packaging, Build Cleanliness & Repository Hygiene
- Eliminated all GCC 14 `-Wall -Wextra` warnings across all headers and all 47 benchmarks; fixed `MetaCompilerValidation`, single-socket NUMA slab testing, and `fork()`-isolated `MemoryPinning` `RLIMIT_MEMLOCK=0` tests (`2,201/2,201` CTest passing, `0` skipped under `sudo`).
- Split Debian/APT packaging into `slabflux-meta` (`Architecture: any`, installs `/usr/bin/slabflux_meta`) as a hard dependency of `libslabflux-dev` (`Architecture: all`), installing `cmake/slabflux_meta.cmake`, `slabfluxConfig.cmake`, `slabflux.pc`, and `DEBIAN/md5sums`.
- Fixed `slabflux_meta` codegen (`context_type`, variadic `REGISTER_CONTEXT`, multi-file `.hpp` primary target scanning) and expanded rootless APT verification (`scripts/test_apt_package.sh`).
- Made DPDK strictly optional in `CMakeLists.txt` (eliminates `-ldpdk`/`-lrte_*` link failures on non-DPDK hosts), guarded DPDK-only tests, and added `<xdp/xsk.h>` / `<bpf/xsk.h>` auto-detection in `xdp_shim.hpp`.
- Added `docs/BUILD_GUIDE.md`, `CHANGELOG.md`, `SECURITY.md`, automated GitHub Release publishing (`.deb` + `SHA256SUMS`) in `.github/workflows/apt-package.yml`, and `tags: ['v*']` trigger in `.github/workflows/ci.yml`.
- Synced API reference (`577/577` valid links), standardized all 215 technology map docs to HFT engineering style, fixed Jekyll Liquid escaping, removed leftover tracked `.orig` backups and empty `scripts/sync_docs.sh`, and sanitized hardcoded local paths.

## [1.0.0] - 2027-01-01

Initial public release of the **SlabFlux** C++20 deterministic execution substrate.

### Core, Concurrency & Transport
- Lock-free wait-free conduits (`spsc_ring_conduit` with register-cached cursors, `spsc_conduit`, `mpmc_conduit`, `mpmc_sharded_conduit`) and pre-faulted HugePage-backed O(1) slab pools (`local_pool`, `mpmc_pool`, `pinned_allocator_spsc`).
- Compile-time static pipeline dispatch (`slabflux::core::pipeline`) and standalone metadata compiler (`slabflux_meta`).
- Hybrid SSO string service (`string_service`) and custom userspace TCP/UDP/IPv4/IPv6/QUIC headers under `include/slabflux/net/`.
- AVX-512 / AVX2 zero-copy HTTP/1.1 parser (`baremetal_parser`), hardware SHA-256 (SHA-NI), HMAC-SHA256 / HKDF, and RFC 8446 AES-128-GCM (`aes_gcm_hardware`) with cached `key_table` (`H¹..H³²`) 512 B double-wave VAES + VPCLMULQDQ fast path.

### Verification, Benchmarks & Initial Packaging
- Continuous sanitizer CI (`g++` & `clang++` with ASan + UBSan + TSan, strict `-Wall -Wextra -Wformat=2 -Wundef`, and B06 zero-allocation-after-ignition gate).
- Competitive benchmark harness (`slabflux-bench` v1.0: B01 SPSC, B02 Seastar cross-core, B03 deterministic pipeline, B04 `io_uring` loopback, B06 memory stability) and Google Benchmark suite (`benchmarks/`).
- Initial Debian/APT packaging (`libslabflux-dev` `.deb`, `pkg-config`, CMake config, GitHub Actions `.deb` CI, and rootless compile test suite).
