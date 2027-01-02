# SlabFlux HFT: Drop-Copy Ledger ([`slabflux/hft/drop_copy_ledger.hpp`](../../../include/slabflux/hft/drop_copy_ledger.hpp))

## 1. Architectural Overview
Namespace: `slabflux::hft`

Regulatory audit logging (MiFID II / CAT) implemented with dynamic containers, file I/O on the critical path, or unaligned structs introduces heap allocation jitter, syscall stalls, and cache-line splits, while omitting an inline integrity check allows silent ring-buffer overwrites or memory corruption to go undetected during post-trade replay.

`drop_copy_ledger` provides a zero-allocation, power-of-two circular audit ring for deterministic, tamper-evident order and risk recording on the HFT hot path. Each recorded event occupies a single 64-byte cache-line-aligned `audit_record` containing a monotonically increasing 1-based sequence number, caller-supplied nanosecond timestamp, order and symbol metadata, pre-trade `risk_reject_reason` decision code, and a 32-bit FNV-1a `integrity_hash`. Upstream order-entry and pre-trade risk paths (`pre_trade_risk.hpp`, `limit_order_book.hpp`) call `record()` to log events, while downstream replay or compliance readers use `get()` and `verify_record()` to inspect and validate retained records.

- **Execution & Memory Contract:** Strictly $O(1)$ per `record()` / `get()` / `verify_record()`, zero heap allocation, `noexcept`, `sizeof(audit_record) == 64` (`alignas(64)`).
- **Concurrency & Durability Model:** Single-writer ring buffer; entries older than `Capacity` are overwritten silently on wrap-around. `integrity_hash` uses non-cryptographic 32-bit FNV-1a for accidental corruption / torn-overwrite detection, not cryptographic authentication.

## 2. Data Structures, Memory Layout & Alignment

### `struct alignas(64) audit_record`
Strictly 64 bytes (`static_assert(sizeof(audit_record) == 64)`), fitting within a single CPU cache line:

| Field | Type | Default | Role / Layout Notes |
| :--- | :--- | :--- | :--- |
| `seq_num` | `uint64_t` | `0` | Monotonic 1-based audit sequence number |
| `timestamp_ns` | `uint64_t` | `0` | Caller-supplied hardware or monotonic timestamp (ns) |
| `order_id` | `uint64_t` | `0` | Order identifier |
| `price` | `int64_t` | `0` | Order price |
| `qty` | `uint32_t` | `0` | Order quantity |
| `side` | `side_t` | `side_t::BUY` | Order side (`BUY` / `SELL`) |
| `risk_code` | `risk_reject_reason` | `risk_reject_reason::ACCEPTED` | Pre-trade risk decision code |
| `flags` | `uint16_t` | `0` | Caller-defined event flags |
| `symbol` | `char[8]` | `{}` | Fixed 8-byte instrument symbol (zero-initialized) |
| `integrity_hash` | `uint32_t` | `0` | FNV-1a 32-bit hash over the preceding 48 bytes |
| `reserved` | `uint32_t` | `0` | Reserved padding |
| `pad` | `uint64_t` | `0` | Explicit tail padding to 64 bytes |

### `template <std::size_t Capacity = 4096> class alignas(64) drop_copy_ledger`
- **Alignment**: `alignas(64)`.
- **Compile-time constraint**: `static_assert((Capacity & (Capacity - 1)) == 0)` — `Capacity` must be a power of 2.
- **Internal state**:
  - `std::array<audit_record, Capacity> ring_{}`: Preallocated circular buffer of 64-byte records.
  - `uint64_t next_seq_{1}`: Next sequence number to assign (starts at `1`).
  - `static constexpr std::size_t MASK = Capacity - 1`: Bitmask for power-of-two ring indexing.

## 3. Algorithms & Invariants
- **FNV-1a Integrity Hashing (`compute_audit_hash`)**: Hashes the first 48 bytes of `audit_record` (all payload fields preceding `integrity_hash`) using 32-bit FNV-1a with offset basis `2166136261u` and prime `16777619u`.
- **Ring Indexing & Overwrite**: `record()` assigns `seq = next_seq_++`, indexes `ring_[seq & MASK]`, zero-initializes the slot (`slot = {}`), populates all fields, copies 8 bytes of `symbol` if non-null, and computes `slot.integrity_hash`. Older entries beyond `Capacity` are overwritten silently.
- **Retention Window Check (`get`)**: Returns `nullptr` if `seq == 0`, `seq >= next_seq_`, or `next_seq_ - seq > Capacity` (evicted/overwritten). Otherwise returns `&ring_[seq & MASK]`.
- **Tamper / Overwrite Verification (`verify_record`)**: Fetches the record via `get(seq)` and verifies both `r->seq_num == seq` and `r->integrity_hash == compute_audit_hash(*r)`.

## 4. Public API & Signatures

```cpp
namespace slabflux::hft {

    struct alignas(64) audit_record { /* ... */ };

    [[nodiscard]] SLAB_FORCE_INLINE uint32_t compute_audit_hash(const audit_record& rec) noexcept;

    template <std::size_t Capacity = 4096>
    class alignas(64) drop_copy_ledger {
    public:
        drop_copy_ledger() noexcept = default;

        SLAB_FORCE_INLINE uint64_t record(
            uint64_t timestamp_ns,
            uint64_t order_id,
            const char symbol[8],
            side_t side,
            int64_t price,
            uint32_t qty,
            risk_reject_reason risk_code,
            uint16_t flags = 0) noexcept;

        [[nodiscard]] SLAB_FORCE_INLINE const audit_record* get(uint64_t seq) const noexcept;
        [[nodiscard]] SLAB_FORCE_INLINE bool verify_record(uint64_t seq) const noexcept;
        [[nodiscard]] SLAB_FORCE_INLINE uint64_t count() const noexcept;
    };

}
```

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp) — `SLAB_FORCE_INLINE`
- [`slabflux/hft/limit_order_book.hpp`](../../../include/slabflux/hft/limit_order_book.hpp) — `side_t`
- [`slabflux/hft/pre_trade_risk.hpp`](../../../include/slabflux/hft/pre_trade_risk.hpp) — `risk_reject_reason`
