# Foundation: Causal Sequencer ([`slabflux/dist/causal_sequencer.hpp`](../../../include/slabflux/dist/causal_sequencer.hpp))

## 1. Theoretical & Hardware Foundation
In distributed, multi-path ingress pipelines, packets carrying monotonic Log Sequence Numbers (LSNs) can arrive out of order due to network multipath routing or NIC RSS queue skew. Restoring strict total order before state-machine execution requires bounded, zero-allocation reordering:

- **Fixed Power-of-Two Sliding Window**: Mapping `lsn` into a power-of-two slot array via `lsn & (WINDOW_SIZE - 1)` eliminates heap allocation, hash tables, and modulo division instructions on the hot path.
- **Bitmask Horizon & Hardware Bit-Scanning (`TZCNT` / `__builtin_ctzll`)**: Maintaining a compact `uint64_t` presence bitmask (1 bit per slot) allows the consumer to check readiness and measure contiguous runs of arrived packets in $O(1)$ bitwise operations rather than scanning the full pointer array.
- **Cache-Line Alignment**: Aligning both the slot array and the presence bitmask array to 64-byte boundaries (`alignas(64)`) prevents false sharing and keeps the bitmask compact in L1 cache.

## 2. Grounding in Codebase
- [`include/slabflux/dist/causal_sequencer.hpp`](../../../include/slabflux/dist/causal_sequencer.hpp):
  - `slabflux::dist::network_packet`: Packet header carrying `uint64_t lsn{0}`.
  - `slabflux::dist::causal_sequencer`:
    - Constants: `WINDOW_SIZE = 2048`, `MASK = WINDOW_SIZE - 1`, `BITMASK_COUNT = WINDOW_SIZE / 64` (32 words).
    - Storage: `alignas(64) std::array<network_packet*, WINDOW_SIZE> slots_{}`, `alignas(64) std::array<uint64_t, BITMASK_COUNT> presence_masks_{}`, and `uint64_t next_expected_lsn_{0}`.
    - `push_and_align(network_packet* p)`: Fast-path returns `p` immediately and increments `next_expected_lsn_` when `lsn == next_expected_lsn_`; otherwise, if `lsn > next_expected_lsn_` and within `WINDOW_SIZE`, stores `p` at `slots_[lsn & MASK]` and sets the corresponding bit in `presence_masks_[idx / 64]`.
    - `poll_ready()`: Checks `presence_masks_` for `next_expected_lsn_`, clears the slot/bit, advances `next_expected_lsn_`, and returns the packet (or `nullptr`).
    - `poll_batch(network_packet** out_batch, size_t max_count)`: Shifts `presence_masks_[mask_idx]` by `bit_idx`, computes contiguous ready entries via `__builtin_ctzll(~current_mask)`, copies up to `max_count` pointers, clears the consumed mask bits, and advances `next_expected_lsn_`.

## 3. References
1. **Lamport, L.** (1978). *Time, Clocks, and the Ordering of Events in a Distributed System*. Communications of the ACM. (Logical clocks and event ordering).
2. **Fidge, C. J.** (1988). *Timestamps in message-passing systems that preserve the partial ordering*. Proceedings of the 11th Australian Computer Science Conference.
3. **Mattern, F.** (1989). *Virtual Time and Global States of Distributed Systems*. Parallel and Distributed Algorithms.
