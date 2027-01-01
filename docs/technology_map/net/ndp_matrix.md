# SlabFlux Net: NDP Matrix ([`slabflux/net/ndp_matrix.hpp`](../../../include/slabflux/net/ndp_matrix.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Kernel neighbor-table lookups (`ndisc` / netlink) require syscall crossings or kernel-space locks, while naive user-space `std::unordered_map` caches protected by mutexes introduce heap allocations, lock contention, and cache-line bouncing across threads resolving destination MAC addresses on the egress path.
- **What It Is For & Where It Fits:** Implements a fixed-capacity, lock-free IPv6 Neighbor Discovery Protocol (NDP) cache (`ndp_matrix`) where each 128-bit IPv6-to-MAC entry (`ndp_entry`) tiles to one 64-byte cache line and is guarded by an optimistic per-entry seqlock. Embedded in `public_tcp_gateway` (`ndp_cache_`) for `O(1)` IPv6-to-MAC resolution on the user-space network path. Use this component whenever concurrent hot-path threads must resolve IPv6 next-hop MAC addresses without locks or allocations.

## 1. Architectural Overview
**Namespace:** `slabflux::net`

`ndp_matrix` is a lock-free, zero-allocation IPv6 Neighbor Discovery Protocol (NDP) resolution table providing $O(1)$ IPv6-to-MAC address lookup. Each entry is sized and aligned to a single 64-byte L1 cache line and protected by an optimistic per-entry seqlock, allowing concurrent readers to resolve MAC addresses without blocking or allocating memory.

- **Execution Model:** Hot-path `noexcept` (`SLAB_HOT`). Designed for lock-free concurrent reads (`resolve`) alongside updates (`insert`).
- **Memory Model:** Fixed-size open-addressed hash table (`ndp_entry table_[Capacity]`) embedded inline.

## 2. Data Structures, Memory Layout & Alignment

### `struct alignas(64) ndp_entry`
| Field | Type | Default | Description |
|---|---|---|---|
| `ip_high` | `std::atomic<uint64_t>` | `0` | Upper 64 bits of the 128-bit IPv6 address. |
| `ip_low` | `std::atomic<uint64_t>` | `0` | Lower 64 bits of the 128-bit IPv6 address. |
| `mac` | `uint8_t[6]` | `{0}` | 48-bit Ethernet MAC address. |
| `_pad1` | `uint16_t` | `0` | Explicit alignment padding before `seqlock`. |
| `seqlock` | `std::atomic<uint32_t>` | `0` | Optimistic sequence lock counter (odd = write in progress, even = consistent). |
| `last_updated_ms` | `std::atomic<uint64_t>` | `0` | Timestamp of the most recent update in milliseconds. |
| `_pad2` | `uint32_t[4]` | `{0}` | Trailing padding to tile the struct to 64 bytes. |

- **Compile-Time Invariant:**
  - `static_assert(sizeof(ndp_entry) == 64, "NDP Entry must tile exactly to one L1 Cache Line");`

### `template<size_t Capacity = 4096> class alignas(64) ndp_matrix`
- **Compile-Time Invariant:**
  - `static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be an exact power of two");`
- **Private Member:** `ndp_entry table_[Capacity]` — Fixed power-of-two array of cache-line-aligned entries.

## 3. Algorithms, Concurrency & Invariants

1. **Hashing (`hash`):**
   - Computes `mix = high ^ low` and folds it to 32 bits via `(mix >> 32) ^ mix`, masked with `(Capacity - 1)`.

2. **Insertion / Update (`insert`):**
   - Ignores the unspecified IPv6 address (`ip[0] == 0 && ip[1] == 0`).
   - Probes up to 8 linear slots (`(h + i) & (Capacity - 1)`).
   - Loads `ip_high` and `ip_low` with `memory_order_relaxed` to find either a matching IPv6 entry or an empty `(0, 0)` slot.
   - Publishes updates under the per-entry seqlock:
     1. Stores `seq + 1` (odd) into `seqlock` with `memory_order_release`.
     2. Copies the 6-byte `mac` and stores `now_ms` into `last_updated_ms` (`memory_order_relaxed`).
     3. Stores `ip[0]` into `ip_high` (`memory_order_relaxed`) and `ip[1]` into `ip_low` (`memory_order_release`).
     4. Stores `seq + 2` (even) into `seqlock` with `memory_order_release`.
   - Silently returns if all 8 probe slots are occupied by other addresses.

3. **Wait-Free / Optimistic Lookup (`resolve`):**
   - Rejects the unspecified IPv6 address (`ip[0] == 0 && ip[1] == 0`).
   - Probes up to 8 linear slots, loading `ip_high` and `ip_low` with `memory_order_acquire`.
   - On match, enters a seqlock read-retry loop:
     - Loads `seq1 = seqlock.load(std::memory_order_acquire)`. If `seq1 & 1`, executes `_mm_pause()` and retries.
     - Copies `table_[idx].mac` (6 bytes) to `out_mac`.
     - Loads `seq2 = seqlock.load(std::memory_order_acquire)` and retries if `seq1 != seq2 || (seq1 & 1)`.
   - Returns `true` on consistent read, or `false` if not found within the 8-slot probe window.

## 4. Public API & Signatures
```cpp
template<size_t Capacity = 4096>
class alignas(64) ndp_matrix {
public:
    ndp_matrix() = default;

    SLAB_HOT void insert(const uint64_t ip[2], const uint8_t* mac, uint64_t now_ms) noexcept;
    SLAB_HOT bool resolve(const uint64_t ip[2], uint8_t* out_mac) const noexcept;
};
```
- **`insert(ip, mac, now_ms)`**: Inserts or updates the MAC mapping and timestamp for a 128-bit IPv6 address (`ip[2]`).
- **`resolve(ip, out_mac)`**: Resolves `ip[2]` into `out_mac` (6 bytes). Returns `true` if found, `false` otherwise.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
