# SlabFlux Net: TCP Spatial OOO Matrix ([`slabflux/net/tcp_spatial_ooo_matrix.hpp`](../../../include/slabflux/net/tcp_spatial_ooo_matrix.hpp))

## 1. Architectural Overview
Naive TCP out-of-order (OOO) reassembly queues allocate linked-list nodes or tree entries per out-of-sequence segment, causing heap allocation jitter, pointer-chasing cache misses, and fragile handling of overlapping-segment edge cases. Within `slabflux::net`, `tcp_spatial_ooo_matrix` eliminates those overheads as a zero-allocation, bitmask-driven OOO TCP segment reassembly matrix on the L4 TCP receive path.

Designed as a single-core, flow-isolated structure owned per TCP connection on a single RSS worker lcore, it tracks a 64 KB (`WINDOW_SIZE`) receive window using an 8 KB byte-granularity `presence_mask` (`1` bit per byte) and a fixed 128-slot `rte_mbuf*` pool (`slots_`). It buffers, overlap-trims, and extracts contiguous in-order raw DPDK `rte_mbuf*` segments for zero-copy reassembly in $O(1)$ time using hardware bit-scan intrinsics (`__builtin_ctzll`).

## 2. Data Structures, Memory Layout & Alignment
### `struct alignas(64) tcp_spatial_ooo_matrix`
- **Constants:**
  - `static constexpr uint32_t WINDOW_SIZE = 65536` — 64 KB receive window.
  - `static constexpr uint32_t MASK_LONGS = WINDOW_SIZE / 64` — `1024` `uint64_t` words (8 KB presence bitmask).
  - `static constexpr uint32_t MAX_MBUFS = 128` — Maximum concurrent buffered OOO segments.
- **Nested `struct alignas(16) mbuf_slot`:**
  - `uint32_t seq` — Starting TCP sequence number (trimmed if overlapping).
  - `uint32_t len` — Payload byte length.
  - `struct rte_mbuf* mbuf` — Raw DPDK packet buffer pointer.
  - `uint16_t payload_offset` — Byte offset to the TCP payload within `mbuf`.
  - `uint8_t flags` — Preserved TCP control flags (e.g., `0x01` for `FIN`).
- **Members:**
  - `uint64_t presence_mask[MASK_LONGS]` — Byte-level occupancy bitmask relative to `base_seq`.
  - `mbuf_slot slots_[MAX_MBUFS]` — Fixed pool of 128 segment descriptors.
  - `uint64_t active_slots_[2]` — 128-bit occupancy bitmap for $O(1)$ free-slot discovery.
  - `uint32_t base_seq{0}` — Modulo sequence base corresponding to bit `0` of `presence_mask`.

## 3. Algorithms, Concurrency & Invariants
- **Window Rebasing (`slide_window`):**
  - Guards against backward/wrapped `current_rcv_nxt` (`static_cast<int32_t>(current_rcv_nxt - base_seq) <= 0`).
  - If `shift_bytes >= WINDOW_SIZE`, calls `reset(current_rcv_nxt)` (freeing all active `rte_mbuf*` via `rte_pktmbuf_free`).
  - Otherwise shifts `presence_mask` right by `shift_words` (`memmove` + zero tail) and `shift_bits` across word boundaries, then updates `base_seq = current_rcv_nxt`.
- **OOO Segment Insertion (`insert_mbuf`):**
  - Handles pure `FIN` segments (`len == 0 && (flags & 0x01)`) as `logical_len = 1`.
  - If `seq - base_seq >= WINDOW_SIZE`, attempts `slide_window(current_rcv_nxt)` before bounds checking `offset >= WINDOW_SIZE`.
  - **Teardrop / Overlap Trimming:** Iteratively trims leading and trailing bytes already set in `presence_mask`, advancing `offset`, `payload_offset`, and `seq` for head overlaps. Returns `false` if `safe_len == 0` or if any interior bit in the target range `[offset, offset + safe_len)` (or wrapped remainder if `logical_len > safe_len`) is already set.
  - Allocates a slot via `__builtin_ctzll(~active_slots_[0/1])`. If all 128 slots are exhausted (`slot_idx == 0xFFFFFFFF`), calls `reset(base_seq)` and returns `false` to force retransmission.
  - Truncates `len = safe_len` and clears `FIN` (`flags &= ~0x01`) if `logical_len > safe_len`. Sets bits in `presence_mask` and stores the slot.
- **Contiguous Extraction (`extract_contiguous_mbuf`):**
  - Checks `offset = current_rcv_nxt - base_seq < WINDOW_SIZE` and verifies the bit at `offset` is set in `presence_mask`.
  - Scans `active_slots_` with `__builtin_ctzll` for `slots_[idx].seq == current_rcv_nxt`.
  - Outputs `out_len`, `out_offset`, `out_flags`, clears the slot and its bits in `presence_mask` (including any wrapped remainder), and advances `base_seq` if the matrix is empty or slides the window if `offset + safe_len >= WINDOW_SIZE`.

## 4. Public API & Signatures
- `tcp_spatial_ooo_matrix()` — Zero-initializes `presence_mask`, `slots_`, and `active_slots_`.
- `SLAB_FORCE_INLINE void reset(uint32_t expected_next_seq) noexcept` — Frees all active `rte_mbuf`s, clears masks/slots, and sets `base_seq = expected_next_seq`.
- `SLAB_HOT void slide_window(uint32_t current_rcv_nxt) noexcept` — Shifts `presence_mask` forward to rebase `base_seq` to `current_rcv_nxt`.
- `SLAB_HOT bool insert_mbuf(uint32_t current_rcv_nxt, uint32_t seq, struct rte_mbuf* mbuf, uint16_t payload_offset, uint32_t len, uint8_t flags) noexcept` — Inserts an OOO `rte_mbuf` into the matrix; returns `false` on overlap, out-of-bounds, or slot saturation.
- `SLAB_HOT struct rte_mbuf* extract_contiguous_mbuf(uint32_t current_rcv_nxt, uint32_t& out_len, uint16_t& out_offset, uint8_t& out_flags) noexcept` — Extracts and removes the next in-order `rte_mbuf*` starting at `current_rcv_nxt`, or returns `nullptr`.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
