# Foundation: Network Architecture

## 1. Theoretical & Hardware Foundation

The `slabflux::net` subsystem implements a deterministic, zero-allocation networking stack designed around cache-line alignment, lock-free concurrency, SIMD integrity verification, and kernel-bypass I/O:

1. **Lock-Free L2 Resolution (`arp_matrix.hpp`)**: `arp_entry` is padded and aligned to 64 bytes (`sizeof(arp_entry) == 64`) and protected by a per-entry `seqlock` (`std::memory_order_acquire`/`release`) with `_mm_pause()` backoff and bounded 8-slot linear probing over a power-of-two table.
2. **SIMD Integrity Envelopes (`autologous_isomorphism.hpp`, `autotelic_chrysalis.hpp`)**:
   - `autologous_isomorphism<T>` uses AVX-512 `VPCONFLICTD` (`_mm512_conflict_epi32`) to validate a 512-bit collision graph and branchlessly revoke `type_id_` to `0` on mismatch.
   - `autotelic_chrysalis<T>` uses AVX-512 BITALG `VPSHUFBITQMB` (`_mm512_bitshuffle_epi64_mask`) to compute an 8-bit fray signature consumed by `egress_shield_wiring::aphasic_horizon_[256]`.
   - `bimodal_shield_wiring` and `egress_shield_wiring` isolate producer/consumer state on 64-byte boundaries (`ingress_state`, `egress_state`).
3. **Predictive Load Shedding (`backpressure_monitor.hpp`)**: `load_shedding_router` tracks egress queue growth velocity in Q16 fixed point using `__rdtsc()` and an EWMA filter, shedding packets when occupancy exceeds 70% of `EgressCapacity` and `velocity_ewma_q16_ > (1 << 14)`.
4. **Kernel-Bypass Transport & O(1) Demux (`network_conduit.hpp`, `demux_gateway.hpp`)**: `network_conduit_uring` uses `io_uring` with `IORING_SETUP_SQPOLL | IORING_SETUP_SQ_AFF`, fixed-file descriptors (`IOSQE_FIXED_FILE`), an O(1) `free_indices_` list, and AVX-512 zeroing on TX completion; `network_conduit_socket` provides a cache-line-isolated SPSC ring with shadow tail/head registers. `demux_gateway` dispatches via a 65,536-entry jump table with `_mm_prefetch` software pipelining.
5. **Seqlock Retransmission & NACKs (`retransmission_buffer.hpp`, `nack_handler.hpp`)**: `retransmission_buffer` pairs a power-of-two circular window with `BUSY_SENTINEL` seqlock fencing and `_mm_prefetch` burst extraction; `nack_handler` fulfills `nack_request`s via `io_uring_prep_send_zc`, adaptive TSC squelching, and `_mm_cldemote`.

## 2. Grounding in Codebase

- [`include/slabflux/net/arp_matrix.hpp`](../../../include/slabflux/net/arp_matrix.hpp) — `arp_entry`, `arp_matrix<Capacity>`
- [`include/slabflux/net/autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp) — `autologous_isomorphism<T>`
- [`include/slabflux/net/autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp) — `autotelic_chrysalis<T>`
- [`include/slabflux/net/backpressure_monitor.hpp`](../../../include/slabflux/net/backpressure_monitor.hpp) — `load_shedding_router<IngressConduit, EgressConduit>`
- [`include/slabflux/net/bimodal_shield_wiring.hpp`](../../../include/slabflux/net/bimodal_shield_wiring.hpp) — `bimodal_shield_wiring<ConduitType, T, Allocator>`
- [`include/slabflux/net/demux_gateway.hpp`](../../../include/slabflux/net/demux_gateway.hpp) — `demux_gateway<PipelineType, ContextType>`, `core::execution::then`
- [`include/slabflux/net/egress_shield_wiring.hpp`](../../../include/slabflux/net/egress_shield_wiring.hpp) — `egress_shield_wiring<ConduitType, T, EgressBackend>`
- [`include/slabflux/net/nack_handler.hpp`](../../../include/slabflux/net/nack_handler.hpp) — `nack_request`, `nack_handler<FrameType, Window>`
- [`include/slabflux/net/network_conduit.hpp`](../../../include/slabflux/net/network_conduit.hpp) — `ConduitEvent`, `wire_frame<T>`, `wire_protocol<T>`, `network_conduit_socket`, `network_conduit_uring`, `network_conduit`
- [`include/slabflux/net/retransmission_buffer.hpp`](../../../include/slabflux/net/retransmission_buffer.hpp) — `retransmission_buffer<FrameType, WindowSize>`

## 3. References

1. **Lamport, L.** (1978). *Time, Clocks, and the Ordering of Events in a Distributed System*. Communications of the ACM. (Core for causal deterministic matrices).
2. **Herlihy, M., & Shavit, N.** (2008). *The Art of Multiprocessor Programming*. (Wait-free pipeline theory).
3. **Litzkow, S., et al.** (1992). *Network boundaries and routing determinism*.
