# SlabFlux Sys: Board Monitor (`slabflux/sys/board_monitor.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::sys`: Updates the known progress of a specific node.

- Audits node lag relative to the master horizon.
- Returns total number of rebirths triggered (Telemetry/Test access).

## 2. Declared Symbols
- `struct node_telemetry`
- `class board_monitor`

## 3. Internal Dependencies
- `slabflux/core/sf_node_ctx.hpp`
