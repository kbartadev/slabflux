# SlabFlux Core: Liveness Watchdog ([`liveness_watchdog.hpp`](../../../include/slabflux/sys/liveness_watchdog.hpp))

## 1. Architectural Overview
In a system that relies on spinning, thread-pinned, lock-free cores, a thread stall is a catastrophic failure. Because these execution paths intentionally bypass OS scheduler preemption, standard kernel-level stall detection and wall-clock timers are insufficient: they suffer from NTP steps, leap seconds, and OS timer jitter, and cannot catch sub-millisecond stalls on a single event.

Defined in [`liveness_watchdog.hpp`](../../../include/slabflux/sys/liveness_watchdog.hpp), `slabflux::sys::liveness_watchdog<Policy>` is an internal, hardware-backed timeline monitor that oversees the progress of the deterministic execution pipeline, generating PANICs or failover signals the moment a processor stalls. Running on an isolated supervisor core, it polls a compute core's `shared_tsc_marker_` against `__rdtsc()` and a fixed `cycle_budget_`. When a stall is detected via `Policy::is_hung`, it executes a branchless halt path (`execute_void_monitor`) that optionally records the anomaly to `security::semiotic_tapestry` and aborts. Use `liveness_watchdog` whenever a deterministic, pinned compute pipeline requires bounded per-event cycle enforcement.

## 2. Microsecond Precision Monitoring

### Time Stamp Counter (RDTSC) Tracking
The watchdog does not rely on OS sleep/wake timers. Instead, it reads the CPU's intrinsic Time Stamp Counter (`RDTSC`). 
During every cycle of the main event loop, the executing core "pets" the watchdog by submitting its current Logical Sequence Number (LSN) and the exact TSC value.

### Out-of-Band Verification
The watchdog verification logic typically runs on a dedicated, isolated housekeeping core. It continuously polls the shared memory signatures updated by the hot-path cores. 
- If the `delta` between the current TSC and the hot-path's last reported TSC exceeds the strict cycle-budget threshold (e.g., indicating a 50-microsecond stall), the watchdog engages the `error_arbiter`.

## 3. Failure Mitigation and Orchestration

### System-Wide Fencing
When a stall is detected (due to an infinite loop, memory bus lockup, or unexpected hardware interrupt), the watchdog initiates a "Shootdown". It issues cross-core memory barriers or NMI (Non-Maskable Interrupts) to fence the locked core, preventing it from emitting corrupted or delayed network packets to external systems.

### Failover Orchestration Integration
The watchdog instantly communicates with the `failover_orchestrator`. If the primary node is deemed mathematically unresponsive, the watchdog drops the high-availability heartbeat, forcing the secondary passive node to instantly take over the IP/MAC addresses via ARP spoofing and resume the causal mesh sequence.

## 4. Operational Invariants
- **Zero Overhead Hot-Path**: Petting the watchdog involves a single non-atomic memory write to an exclusively owned cache line. There are no locks, memory barriers, or cache contentions.
- **Immunity to OS Jitter**: Because the verification operates strictly on relative CPU cycles, it is immune to NTP clock steps, leap seconds, or OS context-switch jitter.

## API & Symbols Reference
- `concept LivenessPolicy`
- `struct default_liveness_policy`
- `using sink_t`
- `is_hung()`
- `execute_valid_monitor()`
- `execute_void_monitor()`
- `bind_tapestry()`
- `stop()`
- `checkpoint()`

## Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/security/kinetic_inscription.hpp`](../../../include/slabflux/security/kinetic_inscription.hpp)
