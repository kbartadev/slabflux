# Foundation: User-Space TCP/IP & OS-Bypass Sockets

## 1. Theoretical & Hardware Foundation
- **Wait-Free / Lock-Free User-Space L2 Resolution:** Bypassing the kernel network stack requires user-space ARP resolution without mutexes or dynamic allocation. `arp_matrix` tiles each `arp_entry` to a single 64-byte L1 cache line and uses a `seqlock` (`memory_order_acquire` / `memory_order_release` with `_mm_pause()`) over an $O(1)$ bounded linear-probing table (8 slots, power-of-two capacity).
- **Hardware-Native Envelope Integrity (AVX-512CD & BITALG):** Rather than relying on software-only checksums or locking queues for payload validation, `autologous_isomorphism` uses AVX-512CD `_mm512_conflict_epi32` (`VPCONFLICTD`) to verify a 512-bit temporal collision graph and branchlessly revoke `type_id_` to `0` on corruption, while `autotelic_chrysalis` uses AVX-512 BITALG `_mm512_bitshuffle_epi64_mask` (`VPSHUFBITQMB`) to fold anchor or payload bit-shearing faults into an 8-bit fray signature.
- **Derivative-Based Predictive Load Shedding:** In OS-bypass polling loops, dropping packets only after a ring is 100% full induces tail-latency spikes. `load_shedding_router` tracks egress occupancy velocity in Q16 fixed-point arithmetic using `__rdtsc()` and an integer IIR EWMA ($\alpha = 0.25$), shedding load preemptively when occupancy exceeds 70% and queue growth velocity exceeds `1 << 14`.

## 2. Grounding in Codebase
- **Headers:**
  - [`include/slabflux/net/arp_matrix.hpp`](../../../include/slabflux/net/arp_matrix.hpp)
  - [`include/slabflux/net/autologous_isomorphism.hpp`](../../../include/slabflux/net/autologous_isomorphism.hpp)
  - [`include/slabflux/net/autotelic_chrysalis.hpp`](../../../include/slabflux/net/autotelic_chrysalis.hpp)
  - [`include/slabflux/net/backpressure_monitor.hpp`](../../../include/slabflux/net/backpressure_monitor.hpp)
- **Verified Symbols & Invariants:**
  - `slabflux::net::arp_entry` (`alignas(64)`, `static_assert(sizeof(arp_entry) == 64)`) and `template<size_t Capacity = 4096> class alignas(64) slabflux::net::arp_matrix` (`insert`, `resolve`).
  - `template <typename T> class alignas(64) slabflux::net::autologous_isomorphism`: Enforces `sizeof(T) <= 32` and `std::is_trivially_copyable_v<T>`; provides `embed_symmetry(uint32_t sequence_clock)` and `extract_and_decouple(uint32_t sequence_clock)`.
  - `template <typename T> class alignas(64) slabflux::net::autotelic_chrysalis`: Enforces `sizeof(T) <= 64` and `std::is_trivially_copyable_v<T>`; provides `weave(uint64_t chronological_heartbeat)`, `execute_silicon_shearing(uint64_t expected_heartbeat)`, `fold_fray(__mmask64)`, and `raw_strand()`.
  - `template<typename IngressConduit, typename EgressConduit> class slabflux::net::load_shedding_router`: `route_incoming_packet(const void* raw_data)` performs Q16 EWMA backpressure shedding before calling `ingress_.try_push(raw_data)`.

## 3. References
1. **Peter, S., Li, J., Zhang, I., Ports, D. R., Woos, D., Krishnamurthy, A., ... & Anderson, T.** (2014). *Arrakis: The operating system is the control plane*. OSDI. (Proves that removing the OS from the data plane and managing TCP directly in user space yields massive latency reductions).
2. **Honda, N., Huici, F., Raiciu, C., & Handley, M.** (2014). *mTCP: a Highly Scalable User-level TCP Stack for Multicore Systems*. USENIX NSDI. (Architectural proofs on lock contention in Linux VFS/sockets and the necessity of user-space TCP flow control).
3. **Postel, J.** (1981). *Transmission Control Protocol*. RFC 793.
4. **Paxson, V., & Allman, M.** (2000). *Computing TCP's Retransmission Timer*. RFC 6298.
