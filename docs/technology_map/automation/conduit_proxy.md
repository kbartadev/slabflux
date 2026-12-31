# SlabFlux Automation: Conduit Proxy (`slabflux/automation/detail/conduit_proxy.hpp`)

## 1. Architectural Overview
`slabflux::automation::detail::conduit_proxy` bridges `io::uring_egress`'s `PipelineLogic` callback contract directly into an `mpmc_sharded_conduit` without intermediate copies or dynamic dispatch.

## 2. Hot-Path Contract
- **`on_raw_frame(EventType* frame, int bytes_received)`**: Guards against null pointers, packs `EventType::ID` and `frame` into a `core::tagged_pointer`, and submits it via `try_push()` to the target `core::mpmc_sharded_conduit<core::tagged_pointer, Capacity, Lanes>`.
