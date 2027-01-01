# slabflux-bench

Independent, reproducible competitive benchmark harness implementing **SlabFlux Head-to-Head Benchmark Plan v1.0**.

Core principle: **measure equivalent work, verify correctness before timing, and report regressions as prominently as improvements.**

## Structure

```text
slabflux-bench/
├── README.md
├── common/
│   └── stats.hpp               # Monotonic timing, percentile extraction, JSON emitter
├── workloads/
│   ├── b01_spsc/               # SPSC ping-pong RTT & throughput (SlabFlux, folly::PCQ, rigtorp::SPSC)
│   ├── b02_cross_core/         # Cross-core execution (SlabFlux vs. Seastar smp::submit_to)
│   └── b03_pipeline/           # 5-stage deterministic pipeline (byte-identical checksum, deadline miss rates)
├── scripts/
│   ├── collect_env.sh          # Hardware/OS/compiler manifest collector
│   └── analyze.py              # 10,000-resample bootstrap 95% CI + classification report generator
├── results/                    # Raw unmodified CSV/JSON run data + hardware_manifest.json
└── reports/                    # Generated statistical reports
```

## Scope & Hardware Limitations

This initial execution covers **B01, B02, and B03** on a single-socket 6-core machine (`AMD Ryzen 5 9600X`, Zen 5, SMT off, Debian 13, GCC 14.2.0). Cross-NUMA (`numactl`), `B04`/`B05` privileged `DPDK`/`AF_XDP`/`io_uring`, and bare-metal `isolcpus`/`SCHED_FIFO` multi-day soak tests are explicitly marked **INCONCLUSIVE / UNMEASURED** until run on suitable bare-metal hardware.
