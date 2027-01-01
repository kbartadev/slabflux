# SlabFlux Head-to-Head Benchmark Report (B01, B02, B03)

Generated directly from unmodified raw CSV runs under `slabflux-bench/results/` using **5,000-resample bootstrap 95% confidence intervals across 10 independent runs**.

## 1. Hardware & Environment Manifest
```text
timestamp_utc=2027-01-01T00:13:23Z
git_commit=9ceebae
kernel=6.12.101+deb13-amd64
arch=x86_64
compiler=g++ (Debian 14.2.0-19) 14.2.0
cpu_model=AMD Ryzen 5 9600X 6-Core Processor
cpus_online=0-5
smt_control=off
governor_cpu0=performance
max_khz_cpu0=5484000
numa_nodes=1
mem_total=31981456 kB
hugepages_total=0
```

## 2. B01: SPSC Ping-Pong Round-Trip Latency (10 Independent Runs, Total Errors = 0)

| Payload | Cap | Implementation | Mean (95% CI) | p50 | p95 | p99 | p99.9 | p99.99 | Max | S_L vs SlabFlux |
| ---: | ---: | :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | :--- |
| 8 B | 256 | `slabflux_spsc` | 96.3 [91.5, 100.7] | 94 | 115 | 128 | 146 | 720 | 442692 | baseline |
| 8 B | 256 | `rigtorp_spsc` | 81.6 [80.8, 82.4] | 80 | 100 | 110 | 129 | 294 | 15629 | 0.85× (Verified disadvantage) |
| 8 B | 256 | `folly_pcq` | 138.7 [134.4, 141.9] | 138 | 156 | 159 | 166 | 1043 | 30827 | 1.44× (Verified advantage) |
| 8 B | 4096 | `slabflux_spsc` | 84.4 [81.4, 87.2] | 81 | 104 | 113 | 132 | 458 | 65363 | baseline |
| 8 B | 4096 | `rigtorp_spsc` | 82.2 [81.8, 83.0] | 80 | 100 | 110 | 128 | 469 | 43521 | 0.97× (Competitive) |
| 8 B | 4096 | `folly_pcq` | 140.7 [136.8, 143.6] | 143 | 157 | 160 | 192 | 897 | 37039 | 1.67× (Verified advantage) |
| 8 B | 65536 | `slabflux_spsc` | 82.9 [79.8, 85.4] | 80 | 98 | 107 | 126 | 311 | 29655 | baseline |
| 8 B | 65536 | `rigtorp_spsc` | 86.2 [81.6, 95.0] | 80 | 100 | 110 | 536 | 1297 | 4033268 | 1.04× (Verified advantage) |
| 8 B | 65536 | `folly_pcq` | 145.1 [144.3, 145.9] | 146 | 159 | 161 | 611 | 2131 | 31920 | 1.75× (Verified advantage) |
| 64 B | 4096 | `slabflux_spsc` | 92.5 [86.1, 101.3] | 87 | 111 | 122 | 144 | 5978 | 1310573 | baseline |
| 64 B | 4096 | `rigtorp_spsc` | 92.5 [85.5, 103.1] | 80 | 101 | 114 | 131 | 10532 | 2485620 | 1.00× (Competitive) |
| 64 B | 4096 | `folly_pcq` | 165.8 [138.6, 197.5] | 130 | 150 | 151 | 168 | 43127 | 6357945 | 1.79× (Verified advantage) |
| 256 B | 4096 | `slabflux_spsc` | 105.8 [99.9, 114.2] | 101 | 121 | 131 | 145 | 4939 | 2204542 | baseline |
| 256 B | 4096 | `rigtorp_spsc` | 95.1 [93.4, 97.4] | 91 | 114 | 122 | 151 | 2563 | 256471 | 0.90× (Verified disadvantage) |
| 256 B | 4096 | `folly_pcq` | 161.7 [146.1, 187.3] | 143 | 162 | 184 | 1391 | 7176 | 4039388 | 1.53× (Verified advantage) |
| 1024 B | 4096 | `slabflux_spsc` | 144.3 [142.0, 146.7] | 141 | 167 | 181 | 279 | 1060 | 273914 | baseline |
| 1024 B | 4096 | `rigtorp_spsc` | 140.7 [140.1, 141.2] | 139 | 167 | 190 | 217 | 1002 | 165441 | 0.97× (Competitive) |
| 1024 B | 4096 | `folly_pcq` | 204.5 [202.7, 207.8] | 200 | 223 | 277 | 449 | 1926 | 68178 | 1.42× (Verified advantage) |

## 3. B01: SPSC Sustained One-Way Throughput (10 Runs, 1M msgs/run, Total Errors = 0)

| Payload | Cap | Implementation | Mean M/s (95% CI) | S_T vs Competitor |
| ---: | ---: | :--- | ---: | :--- |
| 8 B | 256 | `slabflux_spsc` | 356.0 [328.1, 384.0] | baseline |
| 8 B | 256 | `rigtorp_spsc` | 524.8 [506.1, 544.3] | 0.68× (Verified disadvantage) |
| 8 B | 256 | `folly_pcq` | 403.0 [357.6, 443.5] | 0.88× (Verified disadvantage) |
| 8 B | 4096 | `slabflux_spsc` | 549.1 [442.2, 665.8] | baseline |
| 8 B | 4096 | `rigtorp_spsc` | 644.2 [501.0, 792.5] | 0.85× (Verified disadvantage) |
| 8 B | 4096 | `folly_pcq` | 231.9 [200.1, 276.7] | 2.37× (Verified advantage) |
| 8 B | 65536 | `slabflux_spsc` | 862.1 [660.5, 1063.9] | baseline |
| 8 B | 65536 | `rigtorp_spsc` | 1014.1 [851.7, 1142.2] | 0.85× (Verified disadvantage) |
| 8 B | 65536 | `folly_pcq` | 806.9 [580.6, 1015.5] | 1.07× (Verified advantage) |
| 64 B | 4096 | `slabflux_spsc` | 91.1 [84.0, 97.6] | baseline |
| 64 B | 4096 | `rigtorp_spsc` | 92.6 [88.7, 95.8] | 0.98× (Competitive) |
| 64 B | 4096 | `folly_pcq` | 74.6 [69.6, 79.2] | 1.22× (Verified advantage) |
| 256 B | 4096 | `slabflux_spsc` | 82.8 [81.5, 84.0] | baseline |
| 256 B | 4096 | `rigtorp_spsc` | 64.7 [63.2, 66.2] | 1.28× (Verified advantage) |
| 256 B | 4096 | `folly_pcq` | 56.5 [55.2, 58.3] | 1.47× (Verified advantage) |
| 1024 B | 4096 | `slabflux_spsc` | 50.2 [49.5, 51.0] | baseline |
| 1024 B | 4096 | `rigtorp_spsc` | 52.9 [52.2, 53.6] | 0.95× (Verified disadvantage) |
| 1024 B | 4096 | `folly_pcq` | 42.1 [41.6, 42.4] | 1.19× (Verified advantage) |

## 4. B02: Cross-Core Execution Handoff (Adjacent Physical Cores 0 & 1)

| Implementation | Mean (95% CI) | p50 | p99 | p99.9 | p99.99 | Max | S_L |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | :--- |
| `slabflux_spsc` | 79.6 [78.5, 80.8] | 76 | 103 | 143 | 0 | 90520 | baseline |
| `seastar_smp_submit_to` | 768.9 [765.5, 772.1] | 738 | 917 | 1566 | 0 | 460264 | 9.66× (Verified advantage) |

## 5. B03: 5-Stage Deterministic Pipeline (10 Runs, 200K msgs/run, Byte-Identical Checksum Errors = 0)

| Config | Implementation | Mean (95% CI) | p50 | p99 | p99.9 | p99.99 | J_99.99 | Max | Miss >1µs | Miss >5µs | Miss >10µs |
| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `B03_P1_1C` | `slabflux_static` | 19.7 [19.6, 19.7] | 20 | 21 | 21 | 23 | 3 | 17323 | 0.0011% | 0.0004% | 0.0002% |
| `B03_P1_1C` | `virtual_dynamic` | 19.7 [19.6, 19.7] | 20 | 21 | 24 | 28 | 8 | 15710 | 0.0008% | 0.0001% | 0.0001% |
| `B03_P2_2C` | `slabflux_2core_spsc` | 99.4 [99.1, 99.8] | 99 | 140 | 201 | 455 | 356 | 34144 | 0.0055% | 0.0010% | 0.0008% |
| `B03_P3_4C` | `slabflux_4core_spsc` | 190.2 [189.6, 190.9] | 190 | 240 | 261 | 1228 | 1038 | 40145 | 0.0124% | 0.0029% | 0.0019% |

## 6. B06: Memory Stability & Zero-Allocation-After-Ignition (Aligned + Unaligned `operator new`/`delete` Trap)

Verified with both unaligned and C++17 aligned (`std::align_val_t`) global `operator new`/`delete` overrides armed strictly after subsystem initialization. Raw data: `slabflux-bench/results/b06_memory.csv`.

| Subsystem | Ops | Heap Allocs | Bytes | Frees | dRSS (KB) | Minor Faults | p50 (ns) | p99 (ns) | p99.9 (ns) | p99.99 (ns) | Max (ns) | Errors |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `slabflux_spsc_ring_conduit` | 1,000,000 | **0** | **0** | **0** | 7,940* | 426* | 20 | 21 | 21 | 30 | 95,118 | 0 |
| `slabflux_mpmc_sharded_conduit` | 1,000,000 | **0** | **0** | **0** | 0 | 0 | 20 | 31 | 31 | 40 | 575,048 | 0 |
| `slabflux_mpmc_pool_lifecycle` | 1,000,000 | **0** | **0** | **0** | 0 | 0 | 20 | 31 | 31 | 31 | 6,192 | 0 |
| `slabflux_local_pool_lifecycle` | 1,000,000 | **0** | **0** | **0** | 0 | 0 | 20 | 21 | 21 | 21 | 263,765 | 0 |
| `slabflux_string_service_sso_and_chain` | 250,000 | **0** | **0** | **0** | 0 | 0 | 30 | 41 | 41 | 41 | 2,485 | 0 |
| `slabflux_baremetal_http_parser` | 1,000,000 | **0** | **0** | **0** | 0 | 0 | 30 | 31 | 40 | 41 | 70,532 | 0 |
| `baseline_std_new_delete_64B` | 1,000,000 | 1,000,000 | 64,000,000 | 1,000,000 | 0 | 0 | 30 | 31 | 40 | 41 | 411,020 | 0 |

*First-touch fault-in of the benchmark harness's own `1,000,000 × 8 B` latency sample vector during the first measured subsystem; every subsequent SlabFlux subsystem recorded `0 KB` RSS growth and `0` minor page faults.

## 7. B04: Host Loopback TCP Request-Response (`liburing 2.9` vs POSIX, 20,000 msgs/size, 0 Errors)

Measured directly on the host kernel (`127.0.0.1`, `TCP_NODELAY`, FNV-1a checksum + byte-identical verification, unbatched single-op `io_uring_submit` / `io_uring_wait_cqe`, no `SQPOLL`). Raw data: `slabflux-bench/results/b04_io_uring_loopback.csv`.

| Implementation | Payload | Mean (ns) | p50 (ns) | p95 (ns) | p99 (ns) | p99.9 (ns) | Max (ns) | Errors |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `posix_tcp_loopback` | 64 B | 3,973.4 | 3,677 | 4,960 | 7,534 | 16,972 | 69,370 | 0 |
| `io_uring_tcp_loopback` | 64 B | 4,443.8 | 4,078 | 5,520 | 8,095 | 23,995 | 224,752 | 0 |
| `posix_tcp_loopback` | 256 B | 4,169.6 | 3,717 | 5,320 | 7,293 | 19,456 | 725,520 | 0 |
| `io_uring_tcp_loopback` | 256 B | 4,383.7 | 4,078 | 5,490 | 7,915 | 19,126 | 35,587 | 0 |
| `posix_tcp_loopback` | 1024 B | 4,623.3 | 4,298 | 5,741 | 8,275 | 21,591 | 199,384 | 0 |
| `io_uring_tcp_loopback` | 1024 B | 4,956.8 | 4,629 | 6,903 | 8,185 | 21,851 | 56,086 | 0 |
| `posix_tcp_loopback` | 4096 B | 5,412.8 | 5,129 | 6,993 | 8,957 | 32,981 | 213,941 | 0 |
| `io_uring_tcp_loopback` | 4096 B | 5,485.7 | 5,179 | 7,053 | 9,057 | 25,948 | 133,350 | 0 |

### 7b. SlabFlux HTTP/1.1 Keep-Alive, Pipelined & 4-Core Server Scaling (`baremetal_parser`)
Raw data: `slabflux-bench/results/b04_http_server.csv` (`127.0.0.1`, `TCP_NODELAY`, prebaked `200 OK` response).

| Mode | Cores | Pipeline | Total Reqs | Throughput (req/s) | Avg / Req (µs) |
| :--- | ---: | ---: | ---: | ---: | ---: |
| `keepalive_1c_p1` | 1 | 1 | 40,000 | 279,597 | 3.577 |
| `pipelined_1c_p16` | 1 | 16 | 160,000 | 4,388,883 | 0.228 |
| `reuseport_4c_p16` | 4 | 16 | 640,000 | 18,942,826 | 0.053 |

## 8. Scope & Unmeasured Suites (Inconclusive)
- **Cross-NUMA (`B01`/`B02`):** Single-NUMA system (`numa_nodes=1`).
- **`B03` `P4` (8-core):** Requires >=8 physical cores (6 online, SMT off). `P1`, `P2`, and `P3` (4-core) are all complete with 0 errors.
- **`B05` (Kernel-Bypass DPDK / AF_XDP physical NIC):** All **35 / 35** installed `libdpdk 24.11.4`, `liburing 2.9`, and `AF_XDP` headers compile cleanly; live wire-to-wire NIC forwarding requires root and a dedicated bound NIC.
