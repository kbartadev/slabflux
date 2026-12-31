# SlabFlux Dist: Durable Saga Orchestrator (`slabflux/dist/durable_saga_orchestrator.hpp`)

## 1. Architectural Overview
Header in namespace `slabflux::dist`: Emits a deterministic commit marker to the distributed log.

## 2. Declared Symbols
- `enum class saga_status`
- `struct saga_context`
- `class saga_manager`

## 3. Internal Dependencies
- `slabflux/io/durable_journal.hpp`
