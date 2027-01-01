# SLABFLUX RTE Technology Map: Index

## Why This Subsystem Exists
Deterministic execution cannot tolerate OS scheduler preemption, heap allocations, dynamic priority queues, or unmonitored core jitter on the hot path. The Run-Time Environment (RTE) subsystem coordinates hardware pre-flight checks, cache/predictor warm-up, lock-free priority arbitration, backpressure control, fault recording, and async-signal-safe teardown.

## How It Fits Into SlabFlux
The RTE subsystem (`slabflux::rte`) orchestrates the active execution timeline of a SlabFlux node, binding `sys` hardware guards, `io` conduits, `compute` engines, and `security` shields into a single core-pinned, zero-syscall polling loop (`active_environment`).

## 1. Run-Time Environment
- Meta-index mapping the interaction between the runtime state and deterministic core bounds.

## 2. Components & Additional References
- [Environment Docs](./environment.md) — Grand orchestrator (`active_environment` / `environment_builder`) binding pre-allocated NUMA pools, Intel CAT L3 partitioning, `io_uring`, and zero-syscall compute spin loops.
- [Error Arbiter Docs](./error_arbiter.md) — Legacy wait-free SPSC ring buffer (`error_arbiter`) recording cache-line-aligned 32-byte `error_record` entries with `__rdtsc()` timestamps and panic/escalation support.
- [Event Arbiter Docs](./event_arbiter.md) | [Foundation](./event_arbiter_foundation.md) — O(1) hierarchical multi-channel scheduler (`event_arbiter`) polling Admin, Temporal Tick, and Data conduits with a 5-strike anti-starvation rule.
- [Exit Docs](./exit.md) — Async-signal-safe shutdown orchestrator (`exit`) that seals `io::durable_journal`, captures a final `snapshot_manager` snapshot, and writes diagnostics directly to `STDOUT_FILENO`.
- [Flow Controller Docs](./flow_controller.md) — O(1) hysteresis congestion manager (`flow_controller`) monitoring conduit load against 80% upper and 40% lower watermarks to throttle ingress before saturation.
- [Ignition Manifest Docs](./ignition_manifest.md) — Pre-flight startup gatekeeper (`ignition_manifest`) invoking `sys::isa_guard`, `sys::thermal_guard`, and `sys::topology_enforcer` before entering the hot loop.
- [Orthogonal Error Arbiter Docs](./orthogonal_error_arbiter.md) | [Foundation](./orthogonal_error_arbiter_foundation.md) — Wait-free, branchless O(1) error tensor field (`orthogonal_error_arbiter`) encoding error hierarchies as prime-factorized Gödel numbers.
- [Pipeline Warmer Docs](./pipeline_warmer.md) — Pre-traffic I-cache and branch-predictor warmer (`pipeline_warmer`) driving silent dummy events through `Engine::process_internal_silent()` without mutating persistent state.

## Source-Aligned Header Docs
- [Branch Predictor Warmer Docs](./branch_predictor_warmer.md) — Xorshift entropy synthesizer (`branch_target_synthesis`) priming the BTB and I-cache via `engine.on_warming_pulse(seed)` before live traffic arrives.
- [Fractal Node Docs](./fractal_node.md) — Polymorphic `INode` interface and `fractal_node<EnvironmentT>` adapter enabling recursive composition of nested RTE environments.
- [Jitter Audit Docs](./jitter_audit.md) — Post-ignition core silence validator (`jitter_audit`) executing 1,000,000 back-to-back `__rdtsc()` reads to measure worst-case cycle spikes.
