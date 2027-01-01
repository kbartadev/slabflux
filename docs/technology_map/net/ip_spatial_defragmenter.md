# SlabFlux Net: IP Spatial Defragmenter ([`slabflux/net/ip_spatial_defragmenter.hpp`](../../../include/slabflux/net/ip_spatial_defragmenter.hpp))

## 1. Architectural Overview

Kernel IPv4 reassembly relies on per-fragment `sk_buff` heap allocations, linked-list interval sorting, and global hash-table locks—causing tail-latency spikes under out-of-order arrivals and vulnerability to algorithmic complexity and overlap attacks (e.g., CVE-2018-5391 FragmentSmack). Naive user-space reassemblers that allocate per-packet buffers or skip strict contiguity checks suffer from similar jitter and gapped-reassembly leaks. Within `slabflux::net`, `ip_spatial_defragmenter` addresses these constraints with a fixed-capacity, zero-allocation IPv4 spatial reassembly matrix embedded directly in `public_tcp_gateway` on the kernel-bypass ingress path ahead of L4 (`tcp_wire_engine` / TCP flow) processing.

Designed for single-threaded hot-path execution (`SLAB_HOT`, `noexcept`), `ip_spatial_defragmenter` integrates fragmented IPv4 datagrams in $O(1)$ amortized time using hardware CRC32 spatial hashing, an 8-slot bounded linear probe, and a 1-bit-per-byte overlap `presence_mask`. All slot storage (`slots_[Capacity]`) is embedded inline in the class and zero-initialized at construction via `std::memset`, so no dynamic allocations occur during `process_fragment()`. Completed datagrams are reconstructed into a `thread_local` 64-byte-aligned staging buffer (`reassembled_frame`), making the returned `raw_tcp_ipv4_frame*` valid until the next completed reassembly on the same thread.

## 2. Data Structures, Memory Layout & Alignment

### `struct alignas(64) ip_reassembly_slot`
Represents a single in-flight IPv4 datagram reassembly context, aligned to a 64-byte cache-line boundary.

| Field | Type | Default | Description |
|---|---|---|---|
| `src_ip` | `uint32_t` | `0` | Source IPv4 address (network byte order as stored in `raw_tcp_ipv4_frame::ip_src`). |
| `dst_ip` | `uint32_t` | `0` | Destination IPv4 address (`ip_dst`). |
| `ip_id` | `uint16_t` | `0` | IPv4 Identification field (`ip_id`). |
| `protocol` | `uint8_t` | `0` | IPv4 protocol number (`ip_protocol`). |
| `active` | `bool` | `false` | Indicates whether the slot currently holds an active reassembly stream. |
| `total_expected_length` | `uint16_t` | `0` | Total expected payload length in bytes, set when the terminal fragment (`MF == 0`) arrives. |
| `current_bytes_received` | `uint16_t` | `0` | Cumulative non-overlapping payload bytes integrated so far. |
| `highest_byte_received` | `uint32_t` | `0` | Highest byte offset (`offset_bytes + payload_len`) observed; acts as a contiguity guard. |
| `first_active_ts` | `uint64_t` | `0` | Timestamp (`now`) when the slot was allocated, used for 30,000-unit timeout eviction. |
| `presence_mask` | `uint64_t[1024]` | `{0}` | Bitmask with 1 bit per byte covering $1024 \times 64 = 65,536$ bytes (64 KB). |
| `buffer` | `alignas(64) char[65536]` | — | Flat 64 KB spatial reassembly buffer, 64-byte aligned. |

### `template<size_t Capacity = 1024> class alignas(64) ip_spatial_defragmenter`
- **Private Member:** `ip_reassembly_slot slots_[Capacity]` — Fixed-size hash table of reassembly slots.
- **Indexing Constraint:** Hash indexing uses `& (Capacity - 1)`, which assumes `Capacity` is a power of two.

## 3. Algorithms, Concurrency & Invariants

1. **Bounds & Header Validation (`process_fragment`):**
   - Rejects null pointers or frames shorter than 34 bytes (14-byte Ethernet + 20-byte minimum IPv4 header).
   - Extracts `header_len = (ip_ihl_ver & 0x0F) * 4` and rejects `header_len < 20` or `14 + header_len > physical_length`.
   - Converts `ip_len` to host order (`ip_len_host`) and verifies `ip_len_host >= header_len` and `ip_len_host <= physical_length - 14`.
   - Computes `payload_len = ip_len_host - header_len`, `more_fragments = (frag_offset_val & 0x2000) != 0`, and `offset_bytes = (frag_offset_val & 0x1FFF) * 8`.
   - Rejects zero-length payloads and any fragment where `offset_bytes + payload_len > 65535` or `header_len + offset_bytes + payload_len > 65535`.

2. **Hardware CRC32 Spatial Hashing & Linear Probing (CVE-2018-5391 Mitigation):**
   - Mixes the RFC 791 4-tuple (`ip_src`, `ip_dst`, `ip_id`, `ip_protocol`) into a 64-bit value `mix` and hashes it with `_mm_crc32_u64(0xDEADBEEF, mix) & (Capacity - 1)`.
   - Probes up to 8 consecutive slots (`(hash + i) & (Capacity - 1)` for `i` in `0..7`):
     - Matches an existing slot if `slot.active`, `now >= slot.first_active_ts`, `now - slot.first_active_ts <= 30000`, and the 4-tuple matches.
     - Otherwise claims the first inactive or expired (`now < slot.first_active_ts || now - slot.first_active_ts > 30000`) slot, zeroing metadata up to `offsetof(ip_reassembly_slot, buffer)` before initializing the 4-tuple and `first_active_ts = now`.
     - Returns `nullptr` if all 8 probe slots are occupied by active, non-expired streams.

3. **Branchless/Bitmask Overlap Verification:**
   - Maps `[offset_bytes, offset_bytes + payload_len)` onto `presence_mask[1024]` using `start_word`, `end_word`, `start_bit`, and `end_bit`.
   - Performs a two-pass check-then-set for multi-word spans: verifies no bits are already set across `start_word`, intermediate words, and `end_word` before mutating `presence_mask`. Any overlap immediately returns `nullptr` without corrupting the mask.

4. **Contiguity Guard & Frame Reconstruction:**
   - Copies payload bytes to `slot.buffer + offset_bytes`, increments `slot.current_bytes_received`, updates `slot.highest_byte_received`, and sets `slot.total_expected_length = offset_bytes + payload_len` when `!more_fragments`.
   - Completion triggers only when `slot.total_expected_length > 0`, `slot.current_bytes_received == slot.total_expected_length`, and `slot.highest_byte_received == slot.total_expected_length`, mathematically guaranteeing zero gaps and no out-of-bounds bytes (preventing gapped-reassembly information leaks).
   - Marks `slot.active = false`, copies the Ethernet + IPv4 header and reassembled payload into `alignas(64) static thread_local char reassembled_frame[65536 + 128]`, updates `ip_len` to `header_len + total_expected_length`, clears `ip_frag_offset` to `0`, and recomputes `ip_checksum` via `tcp_wire_engine::compute_checksum(&final_hdr->ip_ihl_ver, header_len, 0)`.

## 4. Public API & Signatures
```cpp
template<size_t Capacity = 1024>
class alignas(64) ip_spatial_defragmenter {
public:
    ip_spatial_defragmenter();

    SLAB_HOT raw_tcp_ipv4_frame* process_fragment(
        const raw_tcp_ipv4_frame* frag_hdr,
        size_t physical_length,
        uint64_t now) noexcept;
};
```
- **`ip_spatial_defragmenter()`**: Zero-initializes `slots_`.
- **`process_fragment(frag_hdr, physical_length, now)`**: Integrates a single IPv4 fragment. Returns a pointer to the `thread_local` reconstructed `raw_tcp_ipv4_frame` once all fragments are contiguously received, or `nullptr` if the fragment is invalid, overlapping, timed out / bucket-exhausted, or incomplete.

## 5. Internal Dependencies
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/net/raw_tcp_ipv4_frame.hpp`](../../../include/slabflux/net/raw_tcp_ipv4_frame.hpp)
- [`slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp)
- [`slabflux/net/tcp_wire_engine.hpp`](../../../include/slabflux/net/tcp_wire_engine.hpp)
