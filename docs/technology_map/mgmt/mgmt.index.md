# SLABFLUX Management Technology Map: Index

**Why it exists:** The `mgmt` subsystem provides out-of-band observability and health monitoring without introducing locks, syscalls, or cache-line contention on hot-path compute threads.
**How it fits into SlabFlux:** Dedicated cold-path threads poll cache-isolated atomic event counters (`telemetry_wrapper` / `telemetry_scraper`) and inspect `rte::error_arbiter` and `security::panoptic_reticle` (`nanoscope`) to report throughput and halt on fatal faults or silicon divergence.

## 1. Out-of-Band Telemetry
- [Blueprint: Management Telemetry](./blueprint_telemetry.md) — API quick-reference for `telemetry_wrapper` (relaxed atomic counting) and `telemetry_scraper` (1-second EPS reporting).
- [Foundation: Management Telemetry](./foundation_telemetry.md) — Cache-line isolation (`alignas(64)`) and decoupled cold-path scraping design for zero-stall observability.

## 2. Components & Additional References
- [Management Nanoscope Docs](./management_nanoscope.md) — Cold-path TSC-bounded health loop (`nanoscope::monitor_health`) polling software fault queues and hardware LBR anomalies.
