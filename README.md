<p align="center">
  <img src="./assets/slabflux.svg" alt="Project Logo">
</p>

<h3 align="center">Header-only C++20 deterministic execution substrate — custom userspace TCP/UDP/IP stack, zero-allocation, lock-free, AVX-512 native.</h3>

<p align="center">
  <a href="https://github.com/kbartadev/slabflux/actions/workflows/ci.yml"><img src="https://github.com/kbartadev/slabflux/actions/workflows/ci.yml/badge.svg" alt="SLABFLUX Hot-Path CI"></a>
  <a href="./benchmarks/INDEX.md"><strong>Benchmarks</strong></a> ·
  <a href="#60-second-quickstart"><strong>Quickstart</strong></a> ·
  <a href="./docs/tutorials/tut.index.md"><strong>Tutorials</strong></a> ·
  <a href="./docs/global.index.md"><strong>Specification</strong></a> ·
  <a href="./examples/INDEX.md"><strong>Examples</strong></a>
</p>

---

## Measured Head-to-Head on Identical Hardware

All comparisons measured live on the same machine (**AMD Ryzen 5 9600X**, Zen 5, 6 physical cores, SMT `off`, locked `5484 MHz`, Debian 13, GCC 14.2.0 `-O3 -march=native` / OpenJDK 21 C2 JIT). Full methodology, scope caveats, and reproduction commands: **[`benchmarks/INDEX.md`](./benchmarks/INDEX.md)**.

| Workload | SlabFlux (header-only C++20) | Competitor | Margin |
| :--- | ---: | ---: | :--- |
| **AES-128-GCM (`16 KiB`, 1 core, `key_table`)** | **26.67–27.80 GiB/s** (`549–559 ns`) *(uncached `round_keys`: `18.0–18.3 GiB/s`)* | OpenSSL 3.5.6 (asm): `25.25 GiB/s` | **+5.6% to +10.1% faster** |
| **AES-128-GCM (`1 KiB` / `64 B`, `key_table`)** | **17.44–17.67 / 1.04–1.05 GiB/s** | OpenSSL 3.5.6: `6.76 / 0.65 GiB/s` | **2.58× / +59% faster** |
| **SHA-256 (`16 KiB`, 1 core)** | **2.48–2.49 GiB/s** (`6,120–6,207 ns`) | OpenSSL 3.5.6 (SHA-NI): `2.46 GiB/s` | **+1.2% faster** |
| **HTTP/1.1 Parser (`95 B`, 3h)** | **18.82–20.1 ns/req** (`49.8–53.1 M/s`) | `picohttpparser`: `25.93 ns` · `uWebSockets`: `39.99 ns` · `llhttp`: `52.32 ns` · `Boost.Beast`: `85.72 ns` · `Netty`: `514.6 ns` | **1.38× – 27.3× faster** |
| **HTTP/1.1 Parser (`786 B`, 15h JWT)** | **85.28 ns/req** (**8.58 GiB/s**) | `picohttpparser`: `115.99 ns` · `uWebSockets`: `138.19 ns` · `llhttp`: `243.87 ns` · `Boost.Beast`: `577.1 ns` | **1.36× – 6.7× faster** |
| **Cross-Core SPSC RTT** | **68.7–79.9 ns** mean (`111 ns` p99.9) | `seastar::smp::submit_to`: `761.4 ns` · `LMAX Disruptor 4.0`: `217.4 ns` · `Agrona/Aeron`: `312.3 ns` | **2.7× – 8.4× faster** |
| **Cross-Core SPSC vs C++ Rings** | **76.2–77.5 ns** RTT (`1,305 M/s` peak) | `boost::lockfree::spsc`: `118.4 ns` · `folly::PCQ`: `113.9 ns` · `rigtorp::SPSC`: `78.5 ns` | **1.01× – 1.66× RTT** |
| **MPMC Contention (3P/3C, bulk-64)** | **1.87 G/s** (`1,868 M/s`) | `moodycamel` bulk-64 (tokens): `1,018 M/s` | **1.84× faster** |
| **MPMC 1-by-1 (2P/2C)** | **79.96–91.51 M/s** | `rigtorp::MPMC`: `29.08 M/s` · `moodycamel` (tokens): `29.75 M/s` · `boost::lockfree::queue`: `6.87 M/s` | **2.75× – 12.6× faster** |
| **HTTP/1.1 Server (`4c`, pipelined-16)** | **18.94M req/s** (`0.053 µs/req`) | Single-core `p=1`: `279.6K req/s` (`3.58 µs`) · `p=16`: `4.39M req/s` | **67.7× vs unbatched** |

> *Honest scope notes: `spsc_ring_conduit` is a bare fixed-type C++20 SPSC ring (Seastar/Disruptor/Agrona provide fuller scheduling, fan-out, or cross-process framing). Local bare-metal `io_uring` and `veth` `AF_XDP` benchmarks pass under root (`bm_real_af_xdp_throughput`, `bm_http_passthrough_network_conduit_kernel`, `bm_persistence_overhead`, `bm_io_uring_mock`, `bm_network_throughput`); physical-NIC wire-to-wire `B05` / `p99.99` soak tests require root and a dedicated bound NIC outside CI. Full win/loss/variance notes live in [`benchmarks/INDEX.md`](./benchmarks/INDEX.md).*

---

## Built-In Userspace TCP/UDP/IPv4/IPv6 Stack (DPDK-Backed)

Unlike most C++ low-latency libraries that stop at rings or POSIX wrappers, SlabFlux ships its **own zero-allocation userspace TCP/UDP/IP stack** under [`include/slabflux/net/`](./include/slabflux/net/):

- **TCP state machine & TCB:** [`tcp_flow_engine.hpp`](./include/slabflux/net/tcp_flow_engine.hpp), [`tcp_transmission_control_block.hpp`](./include/slabflux/net/tcp_transmission_control_block.hpp), [`tcp_wire_engine.hpp`](./include/slabflux/net/tcp_wire_engine.hpp)
- **UDP, Multicast & QUIC:** [`virtual_udp_socket.hpp`](./include/slabflux/net/virtual_udp_socket.hpp), [`raw_udp_ipv4_frame.hpp`](./include/slabflux/net/raw_udp_ipv4_frame.hpp), [`raw_udp_ipv6_frame.hpp`](./include/slabflux/net/raw_udp_ipv6_frame.hpp), [`multicast_egress.hpp`](./include/slabflux/net/multicast_egress.hpp), [`nack_handler.hpp`](./include/slabflux/net/nack_handler.hpp), [`retransmission_buffer.hpp`](./include/slabflux/net/retransmission_buffer.hpp), [`quic_engine.hpp`](./include/slabflux/net/quic_engine.hpp)
- **Out-of-order reassembly & IPv4/IPv6 defragmentation:** [`tcp_spatial_ooo_matrix.hpp`](./include/slabflux/net/tcp_spatial_ooo_matrix.hpp), [`ip_spatial_defragmenter.hpp`](./include/slabflux/net/ip_spatial_defragmenter.hpp), [`ip_spatial_defragmenter_ipv6.hpp`](./include/slabflux/net/ip_spatial_defragmenter_ipv6.hpp)
- **O(1) timers & SYN-flood defense:** [`tcp_temporal_wheel.hpp`](./include/slabflux/net/tcp_temporal_wheel.hpp), [`tcp_retransmit_timer.hpp`](./include/slabflux/net/tcp_retransmit_timer.hpp), [`tcp_syn_cookie.hpp`](./include/slabflux/net/tcp_syn_cookie.hpp)
- **Gateway & socket abstractions:** [`tcp_gateway.hpp`](./include/slabflux/net/tcp_gateway.hpp), [`public_tcp_gateway.hpp`](./include/slabflux/net/public_tcp_gateway.hpp), [`virtual_tcp_socket.hpp`](./include/slabflux/net/virtual_tcp_socket.hpp), [`virtual_tcp_listener.hpp`](./include/slabflux/net/virtual_tcp_listener.hpp), [`virtual_tcp_acceptor.hpp`](./include/slabflux/net/virtual_tcp_acceptor.hpp)

> *Verification status: all 35 / 35 installed `libdpdk 24.11.4`, `liburing 2.9`, and `AF_XDP` headers compile cleanly standalone. Live physical-NIC wire-to-wire `B05` benchmarking requires root and a dedicated bound NIC (preflight script: [`run_b05_baremetal.sh`](./slabflux-bench/workloads/b05_kernel_bypass/run_b05_baremetal.sh)).*

---

## 60-Second Quickstart

Header-only — just point `-Iinclude` at the repo with `-std=c++20 -O3 -march=native`:

```cpp
#include "slabflux/core/spsc_ring_conduit.hpp"
#include "slabflux/transport/baremetal_parser.hpp"
#include "slabflux/security/aes_gcm_hardware.hpp"

// 1. Cross-core lock-free SPSC ring (zero post-ignition allocations)
slabflux::core::spsc_ring_conduit<uint64_t, 65536> ring;
ring.try_push(42);
uint64_t out = 0;
ring.try_pop(out);

// 2. AVX-512 / AVX2 fused zero-copy HTTP/1.1 parser (~19 ns/req, 8.58 GiB/s)
slabflux::transport::http_frame frame;
auto status = slabflux::transport::baremetal_parser::parse(raw_http, frame);

// 3. Hardware AES-128-GCM with cached H^1..H^32 (26.7–27.8 GiB/s, RFC 8446)
slabflux::security::aes_gcm_hardware::key_table kt;
slabflux::security::aes_gcm_hardware::init_key_table(raw_key, kt);
slabflux::security::aes_gcm_hardware::encrypt_in_place(kt, iv, seq, buf, len);
```

### Install via APT (`.deb`)

```bash
./scripts/build_deb.sh dist
sudo apt install ./dist/slabflux-meta_1.0.0-1_$(dpkg --print-architecture).deb \
                 ./dist/libslabflux-dev_1.0.0-1_all.deb
```

Installs public headers (`/usr/include/slabflux/`), the compile-time metadata compiler (`/usr/bin/slabflux_meta`), `pkg-config` (`slabflux.pc`), and CMake config (`slabfluxConfig.cmake` + `slabflux_meta.cmake`). See [docs/APT_PACKAGING.md](docs/APT_PACKAGING.md) for header-only installation, CPack DEB, and signed APT repository hosting.

---

## Overview

**SlabFlux** is a modern C++20 deterministic execution layer designed for systems where latency, jitter, and contention directly impact correctness or business value.  
It operates entirely in userspace and provides OS‑level control over scheduling, memory topology, and network I/O—without replacing the host operating system.

SlabFlux is not a traditional “framework.”  
It is a **kernel‑bypass, deterministic compute substrate** engineered for:

- high‑frequency trading,
- real‑time telemetry,
- robotics and autonomous systems,
- ultra‑low‑latency distributed services,
- and any workload where microseconds matter.

By eliminating nondeterministic kernel paths and enforcing strict hardware‑sympathetic execution, SlabFlux enables sub‑microsecond end‑to‑end processing pipelines.

---

## Core Principles

### Deterministic Execution
All pipelines, handlers, and state transitions are cycle‑bounded, branch‑predictable, and jitter‑free.

### Zero Contention
Concurrency is built on SPSC/SPSC‑mesh lock‑free conduits.  
No mutexes, no atomics storms, no shared hot cache lines.

### Zero Allocation
After ignition, SlabFlux forbids dynamic allocation.  
Memory is sourced from pre‑faulted HugePage arenas.

### Hardware‑Sympathetic
Direct control over:

- NUMA placement  
- CPU affinity  
- L3 cache partitioning  
- TLB pre‑faulting  
- AVX‑512/AVX2 vector lanes  

### Kernel‑Bypass I/O
Native integration with:

- **AF_XDP**  
- **DPDK**  
- **io_uring**  
- **bare‑metal NIC egress**  
- **shared‑memory IPC**  

---

## Architecture

SlabFlux is composed of tightly integrated subsystems:

### Core (`slabflux::core`)
Deterministic event lifecycle, HugePage allocator, memory topology, hardware barriers.

### Compute (`slabflux::compute`)
AVX‑accelerated kernels, temporal guards, cycle‑budget enforcement.

### Network & Transport (`slabflux::net`, `slabflux::transport`)
Kernel‑bypass ingress/egress, TCP stream fragmenter/defragmenter, AVX‑optimized HTTP/JSON pipelines.

### Concurrency (`slabflux::core::conduits`)
SPSC/SPSC‑mesh lock‑free conduits with deterministic routing and zero‑stall semantics.

### Distributed Systems (`slabflux::dist`)
Causal mesh, state replication, snapshot sync, failover orchestration.

### Telemetry (`slabflux::hw`)
Nanoscope tracing, TSC‑based timing, cache‑line heatmaps.

### Workflow (`slabflux::workflow`)
Compile‑time DAG routing, ephemeral context engine, deterministic state machines.

---

## Why SlabFlux?

Traditional OS kernels introduce:

- nondeterministic scheduling,  
- unpredictable preemption,  
- cache‑unaware memory movement,  
- NUMA‑unaware thread placement,  
- and high‑variance network I/O paths.

SlabFlux provides:

- deterministic scheduling,  
- deterministic memory access,  
- deterministic network I/O,  
- deterministic state transitions,  
- and deterministic distributed behavior.

This makes it ideal for workloads where latency = revenue or latency = safety.

---

## Use Cases

SlabFlux is engineered for:

- High‑Frequency Trading (HFT)  
- Market‑Making Engines  
- Real‑Time Telemetry  
- Robotics & Autonomous Systems  
- Edge Compute / 5G Core  
- AI Inference Pipelines  
- Ultra‑Low‑Latency Game Servers  
- Industrial Automation / MES  
- Distributed Consensus Systems  

---

## Build Instructions

See **[`docs/BUILD_GUIDE.md`](./docs/BUILD_GUIDE.md)** for full CMake, CTest, standalone sanitizer, `slabflux_meta`, and Debian packaging instructions.

### Linux (Production)
- GCC 12+ / Clang 16+  
- AVX‑512 recommended  
- Requires: `libxdp`, `libbpf`, `liburing`, `libnuma` (optional: `libdpdk`)

### Windows (Research)
- Visual Studio 2022  
- Best‑effort determinism

---

## Verification & Benchmark Status

[![SLABFLUX Hot-Path CI](https://github.com/kbartadev/slabflux/actions/workflows/ci.yml/badge.svg)](https://github.com/kbartadev/slabflux/actions/workflows/ci.yml)

Core hot-path primitives are continuously verified via [`.github/workflows/ci.yml`](./.github/workflows/ci.yml) (`g++` & `clang++` × Debug/Release **ASan+UBSan** and **TSan**) running [`tests/core/verify_hot_path.cpp`](./tests/core/verify_hot_path.cpp) (10/10 PASS locally across all 4 matrix configs):

- **Crypto KATs:** SHA-256 NIST vectors (`""`, `"abc"`), HMAC-SHA256 RFC 4231 Test Case 2, AES-128-GCM round-trip + forged-tag/ciphertext rejection across 18 boundary lengths (`0..16384B`).
- **Concurrency & Safety:** `spsc_ring_conduit` (500K strict FIFO), `mpmc_sharded_conduit` (200K 4T conservation), `mpmc_conduit` (100K 4T conservation), full/empty exhaustion recovery, zero post-ignition heap-allocation trap (`operator new`), `string_service` up to 32 KiB.
- **Canonical Zen 5 Benchmarks** (`AMD Ryzen 5 9600X`, 6 physical cores, SMT off, GCC 14.2.0; **46** regenerated bare-metal JSON artifacts in [`benchmarks/results/2027-01-02/`](./benchmarks/results/2027-01-02/), plus historical locked-`5484 MHz` archive in [`benchmarks/results/2026-12-31/`](./benchmarks/results/2026-12-31/) — full tables in [`benchmarks/INDEX.md`](./benchmarks/INDEX.md)):
  - Cross-core SPSC (`spsc_ring_conduit` / `spsc_conduit`): **68.7–79.9 ns RTT** (`71.8 ns` / `79.7 ns` in `bm_spsc_hft_bench`), **504–725M/s** one-way (`1,305M/s` peak in `rigtorp` harness; batch-64: **3.51–3.71G/s**).
  - Sharded MPMC (`mpmc_sharded_conduit`, L8): **155M/s** 1P/1C 1-by-1; **1.87G/s** 3P/3C bulk-64.
  - AES-128-GCM (16 KiB, exact Intel Algorithm 1 GHASH + 512B double-wave VAES+VPCLMULQDQ): **26.67–27.80 GiB/s** (`27.28–27.58 GiB/s` / `553–559 ns` live in `BM_AES128_GCM_KeyTable_Encrypt`), **11.33–12.07 GiB/s** verified round-trip (`key_table`); uncached `round_keys` overload: **18.03–18.30 GiB/s** encrypt, **9.34–9.49 GiB/s** round-trip.
  - 100-stage static dispatch (non-DCE): **18.1–18.2 ns** vs **114–115 ns** virtual (~6.3×).
  - HTTP/1.1 parser (`baremetal_parser`, AVX-512 + AVX2 fused): **18.82–20.1 ns** (**49.8–53.1M req/s**) on 95 B; **85.28 ns** (**8.58 GiB/s**) on 786 B 15-header requests.
  - SHA-256 (SHA-NI, 16 KiB, register-resident): **2.48–2.49 GiB/s** (`6,120–6,207 ns`).
  - Bare-metal Linux `io_uring` / `AF_XDP` (`veth`): `BM_Real_AF_XDP_Ingress/Egress/Duplex` **2.92M / 5.16M / 6.46M/s** (`178 / 315 / 395 MiB/s`), `BM_Real_Uring_Ingress/Egress` **3.03M / 27.9–28.3M/s** (`1.44 / 13.3–13.5 GiB/s`), `BM_NetworkConduit_KernelTax` **1,694–1,705 ns (`587–591k/s`)**, `BM_IoUring_Durable_Sink_Throughput` **19.1–31.3 GiB/s**.
- **Standalone header audit:** **354 / 393** headers pass `g++ -std=c++20 -fsyntax-only` (**95.2%** of the 372 non-SDK headers; 21 require optional `DPDK`/`libsodium`, 18 have legacy/drift issues).
- **Open / unverified outside CI:** Physical-NIC wire-to-wire `AF_XDP`/`DPDK` `p99.99` soak tests (dedicated bound NIC), multi-socket NUMA testing, and formal third-party certifications.

---

## Documentation

*   **[Documentation Portal](./index.md)**: Detailed architectural deep-dives, API references, and design rationales.
*   **[Specification](./docs/global.index.md)**: The primary entry point for architectural deep-dives, API references, and design rationales.
*   **[Usage Examples](./examples/INDEX.md)**: Implementation patterns ranging from basic SPSC buses to **Autonomous Drone ECS** and high-performance sharding.
*   **[Benchmarks & Methodology](./benchmarks/INDEX.md)**: Source code and protocols for all measurements, including atomic fences, cache-line isolation, and verification.
*   **[Technical Mastery](./docs/tutorials/tut.index.md)**: Guided walkthroughs for mastering C++20 Concept-based pipelines, O(1) memory management, and Hybrid SSO string handling.
*   **[Technology Map & External References](./docs/technology_map/global.index.md)**: A high-level overview of internal component relationships and dependency hierarchy. Structured bibliography of foundational research in lock-free algorithms and high-performance I/O.
*   **[Decision Records (ADRs)](./docs/adrs/adr.index.md)**: Rationale for rejecting OOP Inheritance (ADR 001), Union-Based Slab Pools (ADR 002), and banning MPSC Queues (ADR 003).


---

## Licensing

SlabFlux is distributed under a **Fair‑Code** license:

- Free for individual developers, researchers, and independent projects
- Restricted for corporate production use.

For formal copyright validation, legal compliance reviews, or intellectual property inquiries, please contact the author directly via the dedicated channel:

**Contact:** [kbartadev@gmail.com](mailto:kbartadev@gmail.com)

*(Please refer to the [LICENSE.md](LICENSE.md), [NOTICE.md](NOTICE.md), and [LEGAL_FAQ.md](LEGAL_FAQ.md) files for complete terms, hardware performance advisories, plain-English usage boundaries, and standard liability disclaimers).*

---

## Summary

SlabFlux is a **deterministic userspace execution layer** that provides:

- OS‑level control without replacing the OS  
- kernel‑bypass I/O  
- zero‑contention concurrency  
- zero‑allocation hot paths  
- hardware‑sympathetic scheduling  
- and sub‑microsecond end‑to‑end latency

It is designed for systems where latency and predictability are essential.
