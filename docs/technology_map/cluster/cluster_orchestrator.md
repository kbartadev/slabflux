# SlabFlux Cluster: Cluster Orchestrator (`slabflux/cluster/cluster_orchestrator.hpp`)

## 1. Architectural Overview
Coordinates cluster node lifecycle phases and wait-free health visibility across a 32-node membership matrix backed by `slabflux::io::durable_journal<cluster_event_marker>`.

## 2. Key Primitives
- **`NodeState`**: `SANCTIFIED`, `STABILIZING`, `TRANSITION`, and `REBIRTH` lifecycle states tracked via cache-line aligned `global_node_state` and `last_fatal_error_code`.
- **`pulse_vector`**: Cache-line aligned node record carrying a packed 64-bit `pulse_gate` (`[32-bit epoch | 32-bit sequence]`) incremented by `emit_pulse()`.
- **`cluster_orchestrator`**: Uses a Structure-of-Arrays (SoA) layout decoupling `pulse_gates_` from `membership_matrix_` to enable contiguous vectorized scanning without gather instructions.
