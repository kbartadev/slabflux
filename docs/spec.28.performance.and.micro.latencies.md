# Performance Benchmarks & Micro-Latencies

The SLABFLUX architecture is profiled using [Google Benchmark](https://github.com/google/benchmark) to measure latency and throughput across core subsystems. See [`benchmarks/INDEX.md`](../benchmarks/INDEX.md) for the full canonical report and [`benchmarks/results/2026-12-31/`](../benchmarks/results/2026-12-31/) for the 40 raw JSON artifacts.

## Canonical Highlights (AMD Ryzen 5 9600X, Zen 5, 6 Physical Cores, SMT Off, GCC 14.2.0)
* **Conduit Push (in-core SPSC):** **1.29–1.30 ns** (`bm_conduit_pool`, 769–777M/s).
* **Cross-Core SPSC (`spsc_ring_conduit`):** **69.7 ns RTT** (~34.9 ns one-way), **532–573M/s** (1-item), **3.51–3.67G/s** (batch-64 `spsc_conduit`).
* **Pipeline Dispatch (3-stage CRTP):** **8.12 ns** (`bm_pipeline_dispatch`).
* **100-Stage Dispatch (non-DCE):** **18.2 ns** (Matrix Fusion) vs **114 ns** (virtual inheritance, ~6.3× faster).
* **Latency Histogram (`bm_latency_histogram`):** **15.16 ns** mean; RDTSC tails **p50=38, p90=39, p99=39, p99.9=39** cycles.

## Crypto, SIMD & Parsing
* **AES-128-GCM (16 KiB, 4-ZMM VAES + VPCLMULQDQ):** **18.77 GiB/s (~20.16 GB/s)** encrypt, **9.68 GiB/s** verified encrypt+decrypt round-trip (**14.1×** faster than 1-block scalar AES-NI).
* **SHA-256 (SHA-NI, 16 KiB):** **2.33–2.49 GiB/s** (NIST KAT verified).
* **AVX-512 Delta Scan (`net/delta_compressor.hpp`):** **113–222 GiB/s**.
* **HTTP/1.1 DFA Parser (`baremetal_parser.hpp`):** **35.6 ns** per frame (**28.1M req/s** in-memory).

## String Service (Hybrid SSO)
* After removing the silent 64-chunk cap (`string_service.hpp:162`), fragmented assignment scales linearly: **71.6 ns** (5,000B, **65.05 GiB/s**) and **133 ns** (10,000B, **69.96 GiB/s**), with exact equality verification up to 32,768 bytes (`BM_StringEquality/5000`: **158 ns / 29.49 GiB/s**).

*(Historical Windows 11 / MSVC v143 numbers remain archived at the top of `benchmarks/INDEX.md` and should not be mixed with the canonical Linux/GCC 14.2.0 figures above.)*
