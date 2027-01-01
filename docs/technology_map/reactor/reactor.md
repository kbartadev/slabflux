# SlabFlux Reactor: Dual-Process Gateway & Brain ([`slabflux/reactor/reactor.hpp`](../../../include/slabflux/reactor/reactor.hpp))

## 1. Architectural Overview
Running network I/O, kernel socket syscalls, and business-logic state machines in a single process or thread pool exposes deterministic compute logic to OS scheduler preemption, kernel-stack copies, and lock contention on shared queues.

`reactor.hpp` (`slabflux::reactor`) is a legacy (`@deprecated`, guarded by `#if defined(SLABFLUX_ENABLE_LEGACY)`) architectural sketch illustrating SlabFlux's split-process reactor topology. It separates a network-facing **Gateway Node** (`run_gateway_node()`), which polls raw frames (`transport::raw_tcp_frame`) into an NVMe `io::durable_journal` and forwards `core::tagged_pointer` tokens over a shared-memory IPC ring, from a logic-only **Brain Node** (`run_brain_node()`), which drains token batches into a `workflow::deterministic_saga` state machine. The dual-process architecture relies on lock-free SPSC conduits (`spsc_conduit<core::tagged_pointer, 2048>`), zero-copy NVMe-mapped arena offsets, and busy-wait polling loops using `_mm_pause()`.

> **Deprecation Notice:** This header references removed symbols (`hardware_nic`, `labs::cluster::global_node_state`, `io::shm_arena_duplex`, `io::shm_duplex`). Do not use it for new development; define `SLABFLUX_ENABLE_LEGACY` only when porting legacy code.

## 2. Data Structures, Memory Layout & Alignment
- `alignas(64) std::atomic<bool> system_running{true};` — Cache-line aligned global execution barrier coordinating clean shutdowns across reactor loops.
- `using EventFrame = transport::raw_tcp_frame;` — Wire frame type stored in the durable journal.
- `using TokenConduit = core::spsc_conduit<core::tagged_pointer, 2048>;` — 2048-slot SPSC conduit carrying tagged pointers between the NIC/SHM and logic stages.
- `struct TradingSagaDef` — Example state-machine definition for `workflow::deterministic_saga`:
  - `using state_type = uint32_t;`
  - `using payload_type = uint64_t;`
  - `static inline void transition(state_type& s, payload_type& p, const EventFrame* ev) noexcept` — Sets `s = ev->connection_id;`.
- `alignas(64) core::tagged_pointer incoming_tokens[32];` — Stack-allocated, cache-line aligned 32-token batch buffer in `run_brain_node()`.

## 3. Algorithms, Concurrency & Invariants
- **`run_gateway_node()` (Network Ingress -> NVMe Journal -> IPC Forwarding)**:
  1. Opens `io::durable_journal<EventFrame>` at `"/mnt/nvme/slabflux_audit.log"` (mode `2`) and initializes `io::shm_arena_duplex<2048>` (`"slabflux_ring"`, primary `true`, passing `audit_log.get_arena_base()` for zero-copy offset translation).
  2. Loops while `system_running.load(std::memory_order_relaxed)`:
     - Reserves an NVMe journal slot (`audit_log.reserve_slot()`). If `target_slot == nullptr`, transitions `labs::cluster::global_node_state` to `SAFE_MODE`.
     - Polls `hardware_nic::rx_single(target_slot)` directly into the journal slot (`[[likely]]` branch).
     - On `polled > 0`, calls `audit_log.commit_slot()`, packs `core::tagged_pointer::pack(target_slot->connection_id, target_slot)`, and pushes into `ingress_to_ipc_conduit`.
     - If the conduit is full (`[[unlikely]]`), spins with `_mm_pause()`; if `spin_counter > 100000`, stores `SAFE_MODE` with `std::memory_order_release` and breaks to avoid memory leaks under catastrophic backpressure.
     - Flushes outbound tokens across shared memory via `ipc_bridge.process_egress_burst(ingress_to_ipc_conduit)` and yields with `_mm_pause()`.
- **`run_brain_node()` (IPC Ingestion -> O(1) State Machine -> IPC Egress)**:
  1. Attaches to `io::shm_duplex<2048>` (`"slabflux_ring"`, primary `false`) and instantiates `workflow::deterministic_saga<TradingSagaDef, 65536> logic_engine;`.
  2. Loops while `system_running.load(std::memory_order_relaxed)`:
     - Harvests incoming events via `ipc_bridge.process_ingress_burst(shm_to_logic_conduit)`.
     - Drains up to 32 tokens via `shm_to_logic_conduit.pop_batch(incoming_tokens, 32)`.
     - Dispatches each `EventFrame*` (`incoming_tokens[i].get_address()`) to `logic_engine.on(ev)`.
     - Flushes outbound responses via `ipc_bridge.process_egress_burst(logic_to_shm_conduit)` and yields with `_mm_pause()`.

## 4. Public API & Signatures
All symbols are in `namespace slabflux::reactor` and active only when `SLABFLUX_ENABLE_LEGACY` is defined:
- `alignas(64) std::atomic<bool> system_running{true};`
- `using EventFrame = transport::raw_tcp_frame;`
- `using TokenConduit = core::spsc_conduit<core::tagged_pointer, 2048>;`
- `void run_gateway_node()`
- `struct TradingSagaDef` (`state_type`, `payload_type`, `static inline void transition(state_type& s, payload_type& p, const EventFrame* ev) noexcept`)
- `void run_brain_node()`

## 5. Internal Dependencies
- [`slabflux/io/shm_duplex.hpp`](../../../include/slabflux/io/shm_duplex.hpp)
- [`slabflux/io/durable_journal.hpp`](../../../include/slabflux/io/durable_journal.hpp)
- [`slabflux/workflow/state_machine.hpp`](../../../include/slabflux/workflow/state_machine.hpp)
- [`slabflux/core/spsc_conduit.hpp`](../../../include/slabflux/core/spsc_conduit.hpp)
- [`slabflux/transport/wire_protocol.hpp`](../../../include/slabflux/transport/wire_protocol.hpp)
