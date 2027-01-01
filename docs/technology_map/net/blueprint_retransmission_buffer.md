# Blueprint: retransmission_buffer.hpp

**Header:** [`include/slabflux/net/retransmission_buffer.hpp`](../../../include/slabflux/net/retransmission_buffer.hpp)

## 1. Architectural Role
`retransmission_buffer` is an O(1), zero-allocation sliding-window cache of outbound `FrameType` payloads indexed by Logical Sequence Number (`sequence_id`) in `slabflux::net`. It uses per-slot seqlock-style `published_lsn` atomic versioning so concurrent NACK readers can safely retrieve historical frames without locks or torn reads, and tracks `last_sent_tsc` per slot for `nack_handler` squelching.

## 2. Core Components & API Quick-Reference
- **Class**: `template<typename FrameType, size_t WindowSize> class retransmission_buffer` (`namespace slabflux::net`)
  - **Compile-time constraint**: `(WindowSize & (WindowSize - 1)) == 0` (power-of-two `WindowSize` for `MASK = WindowSize - 1`).
  - **Slot Layout**:
    - `struct retrans_slot`:
      - `FrameType frame`
      - `std::atomic<uint64_t> published_lsn{0xFFFFFFFFFFFFFFFF}` (`BUSY_SENTINEL = 0xFFFFFFFFFFFFFFFE`)
      - `alignas(64) uint64_t last_sent_tsc{0}`
    - `alignas(64) retrans_slot slots_[WindowSize]`
  - **Methods**:
    - `retransmission_buffer() noexcept`
    - `uint64_t& last_sent(uint64_t lsn) noexcept` — returns mutable reference to `slots_[lsn & MASK].last_sent_tsc`.
    - `inline void insert(const FrameType& frame) noexcept` — checks monotonicity (`frame.sequence_id < existing && existing != 0xFFFFFFFFFFFFFFFF` returns early), marks `published_lsn` as `BUSY_SENTINEL` with a release fence, copies `frame`, and release-stores `frame.sequence_id`.
    - `inline const FrameType* get(uint64_t lsn) const noexcept` — performs a seqlock-style acquire read (`v1 == lsn`, acquire fence, `v1 == v2`), returning `&slot.frame` or `nullptr` if overwritten/busy.
    - `SLAB_FORCE_INLINE size_t extract_burst(const uint64_t* missing_lsns, size_t count, const FrameType** out_frames) const noexcept` — prefetches `slots_[missing_lsns[i + 2] & MASK]` (`_MM_HINT_T0`), checks `published_lsn.load(std::memory_order_acquire) == missing_lsns[i]`, and writes matching frame pointers to `out_frames`, returning the count found.

## 3. Integration & Constraints
- **FrameType Contract**: `FrameType` must expose a `sequence_id` field (comparable with `uint64_t`) and be copy-assignable.
- **Concurrency**: `insert` assumes a single writer per slot (or monotonic sequence progression); `get` and `extract_burst` support lock-free concurrent reads via `published_lsn` acquire/release synchronization.
- **Pointer Lifetime**: Pointers returned by `get()` and `extract_burst()` refer directly into `slots_` and remain valid only until `sequence_id + WindowSize` overwrites that slot.
- **Header**: [`include/slabflux/net/retransmission_buffer.hpp`](../../../include/slabflux/net/retransmission_buffer.hpp)
- **Sibling Docs**: [retransmission_buffer.md](retransmission_buffer.md), [foundation_retransmission_buffer.md](foundation_retransmission_buffer.md), [blueprint_nack_handler.md](blueprint_nack_handler.md), [blueprint_retransmission_nack.md](blueprint_retransmission_nack.md)
