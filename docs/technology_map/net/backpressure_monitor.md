# SlabFlux Net: Backpressure Monitor ([`slabflux/net/backpressure_monitor.hpp`](../../../include/slabflux/net/backpressure_monitor.hpp))

## 1. Architectural Overview

Naive network ingress loops that forward every packet until the downstream queue is completely full—or rely on blocking synchronization—suffer from tail-drop bursts, head-of-line blocking, and compute-core saturation during traffic storms. Within `slabflux::net`, `load_shedding_router` addresses this by sitting at the network polling boundary between raw packet ingress and the `IngressConduit` feeding the compute core ("the Chip"), while continuously observing the downstream `EgressConduit`.

Designed to be invoked exclusively by the Linux/network polling thread (not the compute thread), `load_shedding_router` operates with zero dynamic allocations. On each incoming packet, it samples approximate egress occupancy (`egress_.approx_size()`) and hardware cycle timestamps (`__rdtsc()`), maintaining a fixed-point Q16 EWMA of egress queue growth velocity. When `EgressConduit` exceeds 70% capacity and is filling rapidly (`velocity_ewma_q16_ > (1 << 14)`), it preemptively sheds incoming packets at the polling boundary to shield the compute pipeline from network storms.

## 2. Data Structures, Memory Layout & Alignment

### `template<typename IngressConduit, typename EgressConduit> class load_shedding_router`
- **Template Parameters**:
  - `IngressConduit`: Mutable conduit type supporting `bool try_push(const void*)`.
  - `EgressConduit`: Const-qualified conduit type supporting `size_t approx_size() const`.
- **Private Fields**:
  - `IngressConduit& ingress_` — Reference to the ingress conduit feeding the compute core.
  - `const EgressConduit& egress_` — Const reference to the egress conduit monitored for backpressure.
  - `const size_t EgressCapacity` — Configured capacity of the egress conduit used for watermark calculation.
  - `uint64_t last_tsc_{ 0 }` — Timestamp counter (`__rdtsc()`) from the previous packet arrival.
  - `size_t last_occupancy_{ 0 }` — Egress queue occupancy recorded at `last_tsc_`.
  - `int64_t velocity_ewma_q16_{ 0 }` — Fixed-point Q16 exponentially weighted moving average of egress queue growth velocity (items per TSC tick, scaled by $2^{16}$).
  - `uint64_t dropped_frames_{ 0 }` — Monotonic counter of frames dropped either by predictive load shedding or full ingress conduit.

## 3. Algorithms, Concurrency & Invariants
1. **Egress State Sampling**:
   - Reads `egress_occupancy = egress_.approx_size()` and `now = __rdtsc()`.
2. **Predictive Load Shedding (Derivative + EWMA Filter)**:
   - Skipped on the very first call (`last_tsc_ == 0`).
   - Computes `dt = now - last_tsc_` and `dq = static_cast<int64_t>(egress_occupancy) - static_cast<int64_t>(last_occupancy_)`.
   - Computes instantaneous velocity in Q16 fixed-point: `inst_velocity = (dq << 16) / (dt > 0 ? dt : 1)` (guards against division by zero if TSC delta is non-positive).
   - Updates the fast IIR filter (EWMA with $\alpha = 0.25$):
     `velocity_ewma_q16_ = (velocity_ewma_q16_ * 3 + inst_velocity) / 4`.
   - **Shedding Condition**: If `egress_occupancy > (EgressCapacity * 7 / 10)` (above 70% capacity) **AND** `velocity_ewma_q16_ > (1 << 14)` (positive growth rate exceeding $0.25$ in Q16), increments `dropped_frames_` and returns immediately without updating `last_tsc_` or `last_occupancy_`, and without pushing to `ingress_`.
3. **Ingress Forwarding**:
   - Updates `last_tsc_ = now` and `last_occupancy_ = egress_occupancy`.
   - Calls `ingress_.try_push(raw_data)`; if the ingress conduit is full (`false`), increments `dropped_frames_`.

## 4. Public API & Signatures
- `load_shedding_router(IngressConduit& in, const EgressConduit& out, size_t cap)` — Binds the ingress conduit, egress conduit, and `EgressCapacity`.
- `void route_incoming_packet(const void* raw_data)` — Evaluates egress backpressure and either sheds the packet or forwards `raw_data` into `ingress_`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
