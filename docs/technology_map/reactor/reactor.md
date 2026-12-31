# SlabFlux Reactor: Dual-Process Gateway & Brain (`slabflux/reactor/reactor.hpp`)

## 1. Architectural Overview
Demonstrates the split-process SlabFlux reactor pattern connecting a network-facing **Gateway Node** to a logic-only **Brain Node** across a shared-memory IPC ring backed by an NVMe `durable_journal`.

## 2. Processes
- **`run_gateway_node()`**: Reserves a slot in `io::durable_journal<EventFrame>`, receives frames into it, commits asynchronously, pushes `core::tagged_pointer` tokens into an `spsc_conduit` (with `_mm_pause()` backpressure handling and a `SAFE_MODE` fallback), and flushes bursts across `io::shm_arena_duplex<2048>` using zero-copy arena offset translation.
- **`run_brain_node()`**: Attaches as the secondary side of `io::shm_duplex<2048>`, harvests ingress bursts into a local conduit, batches up to 32 tokens per pass into a `workflow::deterministic_saga<TradingSagaDef, 65536>`, and flushes outbound responses back across shared memory.

## 3. Global Barrier
- **`system_running`**: Cache-line aligned (`alignas(64)`) `std::atomic<bool>` coordinating clean shutdowns.
