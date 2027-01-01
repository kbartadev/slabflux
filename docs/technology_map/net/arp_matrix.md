# SlabFlux Net: ARP Matrix ([`slabflux/net/arp_matrix.hpp`](../../../include/slabflux/net/arp_matrix.hpp))

## 1. Architectural Overview
Standard OS ARP resolution requires syscalls and kernel-stack transitions, while a `std::unordered_map` guarded by `std::mutex` introduces heap allocation jitter, pointer-chasing cache misses, and lock contention between readers and writers on the packet egress path.

In `slabflux::net`, `arp_matrix` is a fixed-capacity, lock-free, O(1), zero-allocation IPv4-to-MAC lookup table for SlabFlux's hot-path packet egress. Organized as a fixed-size open-addressed hash table of `alignas(64)` cache-line-sized `arp_entry` slots to prevent false sharing, it uses bounded linear probing (maximum 8 slots) and per-entry seqlocks so egress threads can resolve MAC addresses without blocking while update paths insert entries concurrently. Use it whenever L2 Ethernet framing on the hot path requires deterministic, zero-allocation IPv4-to-MAC resolution.

## 2. Data Structures, Memory Layout & Alignment

### `arp_entry` Struct
```cpp
struct alignas(64) arp_entry {
    std::atomic<uint32_t> ip{0};               // 4 bytes
    uint8_t mac[6]{0};                         // 6 bytes
    uint16_t _pad1{0};                         // 2 bytes
    std::atomic<uint32_t> seqlock{0};          // 4 bytes
    std::atomic<uint64_t> last_updated_ms{0};  // 8 bytes
    uint32_t _pad2[10]{0};                     // 40 bytes
};
```
- **Compile-Time Constraints:** `static_assert(sizeof(arp_entry) == 64, "ARP Entry must tile exactly to one L1 Cache Line");`

### `arp_matrix` Class
```cpp
template<size_t Capacity = 4096>
class alignas(64) arp_matrix
```
- **Compile-Time Constraints:** `static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be an exact power of two");`
- **Private Members:** `arp_entry table_[Capacity];`

## 3. Algorithms, Concurrency & Invariants
1. **Bounded Linear Probing:**
   - Rejects `ip == 0` immediately (`insert` returns; `resolve` returns `false`).
   - Computes `hash = ip & (Capacity - 1)` and probes at most 8 consecutive slots: `idx = (hash + i) & (Capacity - 1)` for `i = 0..7`, bounding lookup and insertion to O(1).
2. **Seqlock Insertion (`insert`):**
   - Loads `table_[idx].ip` with `std::memory_order_relaxed` to find either a matching `ip` or an empty slot (`0`).
   - Loads `seqlock` (`memory_order_relaxed`) and stores `seq + 1` (odd = write in progress) with `std::memory_order_release`.
   - Writes `mac` (6 bytes via `std::memcpy`), `last_updated_ms` (`memory_order_relaxed`), and `ip` (`std::memory_order_release`).
   - Stores `seq + 2` (even = write complete) into `seqlock` with `std::memory_order_release`.
3. **Lock-Free Resolution (`resolve`):**
   - Scans up to 8 probe slots comparing `table_[idx].ip.load(std::memory_order_acquire) == ip`.
   - On match, enters a seqlock read loop:
     - Loads `seq1 = table_[idx].seqlock.load(std::memory_order_acquire)`.
     - If `seq1 & 1` is non-zero (writer active), executes `_mm_pause()` and retries.
     - Copies 6 bytes from `table_[idx].mac` to `out_mac`.
     - Loads `seq2 = table_[idx].seqlock.load(std::memory_order_acquire)` and repeats while `seq1 != seq2 || (seq1 & 1)`.
   - Returns `true` on consistent read, `false` if not found within 8 probes.

## 4. Public API & Signatures
- `struct alignas(64) arp_entry`
- `template<size_t Capacity = 4096> class alignas(64) arp_matrix`
  - `arp_matrix() = default`
  - `SLAB_HOT void insert(uint32_t ip, const uint8_t* mac, uint64_t now_ms) noexcept`
  - `SLAB_HOT bool resolve(uint32_t ip, uint8_t* out_mac) const noexcept`

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
