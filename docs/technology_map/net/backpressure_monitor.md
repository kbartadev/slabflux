# SlabFlux Net: Backpressure Monitor (`slabflux/net/backpressure_monitor.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::net`: Preemptive Load Shedding Router.

- Called by the Linux/Network polling thread (NOT the Chip).

## 2. Declared Symbols
- `class load_shedding_router`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
