# SlabFlux Net: Delta Broadcaster ([`slabflux/net/delta_broadcaster.hpp`](../../../include/slabflux/net/delta_broadcaster.hpp))

## 1. Architectural Overview

Replicating an entire simulation `State` over the network on every tick wastes PCIe/NIC bandwidth and serialization cycles when only a small fraction of state fields actually change. Within `slabflux::net`, `delta_broadcaster<State>` is a single-writer state-diffing broadcaster that sits between the simulation state producer and `networked_replicator<delta_block>`, scattering only the modified 64-byte cache-line segments of large POD simulation state where per-tick mutations are sparse.

On each `broadcast_state` call, it compares `current_truth` against a cache-line-aligned `previous_truth` baseline via `delta_compressor::generate_delta`, frames each changed `delta_block` into a `wire_frame_lsn<delta_block>` (`cluster_id = 0x4653`, `type_id = 2`), and dispatches only the modified blocks through `networked_replicator<delta_block>` using `_mm_prefetch` software pipelining before updating `previous_truth`.

## 2. Data Structures, Memory Layout & Alignment

### `template<typename State> class delta_broadcaster`
- **Private Fields**:
  - `alignas(64) State previous_truth` — Cache-line-aligned copy of the last broadcast state, used as the baseline for AVX-512 aligned delta comparisons.
  - `networked_replicator<delta_block>& replicator` — Reference to the underlying replicator responsible for `scatter(&frame)`.
- **Local Stack Buffers in `broadcast_state`**:
  - `alignas(64) delta_block deltas[1024]` — Fixed-capacity stack array holding up to 1024 changed 64-byte blocks.
  - `wire_frame_lsn<delta_block> frame` — Hardware-aligned wire frame populated with `lsn`, `cluster_id = 0x4653`, and `type_id = 2`.

## 3. Algorithms, Concurrency & Invariants
1. **SIMD Delta Extraction**:
   - Invokes `delta_compressor::generate_delta(&current_truth, &previous_truth, sizeof(State)/sizeof(float), deltas)`.
   - Early-outs if `changed == 0` (`SL_EXPECT_FALSE(changed == 0)`).
2. **Wire Frame Formulation & Software-Pipelined Scatter**:
   - Sets `frame.lsn = lsn`, `frame.cluster_id = 0x4653`, and `frame.type_id = 2` (fixed delta marker).
   - Iterates `i` from `0` to `changed - 1`:
     - If `i + 1 < changed`, issues `_mm_prefetch(reinterpret_cast<const char*>(&deltas[i+1]), _MM_HINT_T0)` to hide L1 cache latency during the `io_uring` scatter phase.
     - Assigns `frame.payload = deltas[i]` and calls `replicator.scatter(&frame)`.
3. **History Update**:
   - Copies `current_truth` into `previous_truth` via `std::memcpy(&previous_truth, &current_truth, sizeof(State))`.

## 4. Public API & Signatures
- `void broadcast_state(const State& current_truth, uint64_t lsn)` — Computes modified `delta_block`s between `current_truth` and `previous_truth`, scatters each as a `wire_frame_lsn<delta_block>` tagged with `lsn`, and updates `previous_truth`.

## 5. Internal Dependencies
- [`slabflux/net/delta_compressor.hpp`](../../../include/slabflux/net/delta_compressor.hpp)
- [`slabflux/net/networked_replicator.hpp`](../../../include/slabflux/net/networked_replicator.hpp)
