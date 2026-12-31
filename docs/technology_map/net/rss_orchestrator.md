# SlabFlux Net: RSS Orchestrator (`slabflux/net/rss_orchestrator.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::net::detail`: Configures the physical NIC with TCP 4-Tuple RSS.

- Orchestrates and pins the Nexus loops to isolated physical cores.
- Polls DPDK hardware telemetry natively.
- Exposes the raw TSC heartbeat from the pinned nexus loop.

## 2. Declared Symbols
- `class rss_orchestrator`
- `struct worker_context`
- `struct sigaction`
- `struct rte_mempool`
- `struct rte_eth_conf`
- `struct rte_eth_stats`

## 3. Internal Dependencies
- `slabflux/core/hot_path_alignment.hpp`
- `slabflux/core/thread_context.hpp`
- `slabflux/net/matrix_nexus.hpp`
