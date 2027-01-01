# SlabFlux Net: IP Spatial Defragmenter IPv6 ([`slabflux/net/ip_spatial_defragmenter_ipv6.hpp`](../../../include/slabflux/net/ip_spatial_defragmenter_ipv6.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Unlike IPv4, IPv6 moves fragmentation into variable-length extension header chains (Next Header `44`). Standard OS network stacks allocate dynamic reassembly queues, incur lock contention, and risk unbounded extension-header traversal or signed-offset wraparound DoS bugs when parsing malformed packets.
- **What It Is For & Where It Fits:** Provides a zero-allocation IPv6 spatial reassembly matrix (`ip_spatial_defragmenter_ipv6`) with a bounded 8-hop extension-header walk, two-pass check-then-set `presence_mask` overlap detection, and `thread_local` frame reconstruction. Instantiated alongside its IPv4 counterpart inside `public_tcp_gateway` to reassemble fragmented IPv6 datagrams before L4 protocol dispatch. Use this component on kernel-bypass IPv6 ingress paths that require deterministic, bounded-memory fragment reassembly.

## 1. Architectural Overview
**Namespace:** `slabflux::net`

`ip_spatial_defragmenter_ipv6` is a zero-allocation IPv6 datagram defragmenter that reassembles fragmented IPv6 packets using an in-place spatial matrix (`frag_entry` slots). It walks IPv6 extension headers to locate the Fragment Header (Next Header `44`), validates fragment boundaries, checks for byte-level overlaps via a 64 KB bitmask, and emits a reconstructed contiguous frame in a `thread_local` buffer.

- **Type Alias:** `using raw_ipv6_header = raw_tcp_ipv6_frame;`
- **Execution Model:** Hot-path `noexcept` (`SLAB_HOT`). Reassembled frames are staged in `alignas(64) static thread_local char reassembled[65536 + 128]`, so each call returning a non-null pointer invalidates any prior returned pointer on the same thread.
- **Memory Model:** All `MaxConcurrentFrags` reassembly slots are statically embedded in `slots_` and zero-initialized in the constructor.

## 2. Data Structures, Memory Layout & Alignment

### `template <size_t MaxConcurrentFrags = 1024> class alignas(core::CACHE_LINE_SIZE) ip_spatial_defragmenter_ipv6`

#### Private Nested Struct: `struct alignas(64) frag_entry`
| Field | Type | Default | Description |
|---|---|---|---|
| `src_ip` | `uint64_t[2]` | `{0, 0}` | 128-bit source IPv6 address. |
| `dst_ip` | `uint64_t[2]` | `{0, 0}` | 128-bit destination IPv6 address. |
| `frag_id` | `uint32_t` | `0` | 32-bit IPv6 Fragment Identification value. |
| `active` | `bool` | `false` | Whether the slot is currently occupied by an active fragment stream. |
| `total_expected_length` | `uint32_t` | `0` | Expected reassembled payload length, set when `M` (More Fragments) is `0`. |
| `current_bytes_received` | `uint32_t` | `0` | Total non-overlapping payload bytes received. |
| `highest_byte_received` | `uint32_t` | `0` | Maximum `offset_bytes + payload_len` observed (contiguity guard). |
| `first_active_ts` | `uint64_t` | `0` | Allocation timestamp (`now`) for 30,000-unit timeout eviction. |
| `presence_mask` | `uint64_t[1024]` | `{0}` | 1-bit-per-byte presence bitmask covering 65,536 bytes (64 KB). |
| `buffer` | `alignas(64) char[65536]` | — | 64-byte-aligned 64 KB spatial reassembly buffer. |
| `header_len` | `uint32_t` | `0` | Length of the unfragmentable header prefix (`l4_offset`, up to 128 bytes). |
| `next_header` | `uint8_t` | `0` | Next Header field extracted from the Fragment Header (`data[l4_offset]`). |
| `original_header` | `char[128]` | `{0}` | Saved unfragmentable Ethernet + IPv6 + extension header prefix. |

- **Private Member:** `frag_entry slots_[MaxConcurrentFrags]` — Fixed-size hash table. Hash masking uses `& (MaxConcurrentFrags - 1)`, requiring `MaxConcurrentFrags` to be a power of two.

## 3. Algorithms, Concurrency & Invariants

1. **Bounded IPv6 Extension-Header Walk (`process_fragment`):**
   - Requires `!hdr` to be false and `physical_length >= 54` (14-byte Ethernet + 40-byte IPv6 fixed header).
   - Walks up to 8 extension headers (`hop < 8`) starting at `l4_offset = 54` and `nxt_hdr = hdr->ipv6_nxt`, stopping early on TCP (`6`), UDP (`17`), or No Next Header (`59`).
   - Enforces `l4_offset <= 128` and `l4_offset + 8 <= physical_length` at each step to match `original_header[128]` and prevent out-of-bounds reads.
   - When `nxt_hdr == 44` (Fragment Header), reads the 16-bit fragment offset/flags (`raw_fo`) and 32-bit fragment ID (`raw_fid`) via `std::memcpy`, extracts `more_fragments = (frag_offset_val & 1) != 0`, `offset_bytes = frag_offset_val & 0xFFF8u`, and `frag_id`.
   - For non-fragment extension headers, advances `l4_offset` by `(ext_hdr_len + 1) * 8` using unsigned arithmetic (`ext_len <= 128u - (l4_offset - 54u)`) to prevent signed integer infinite-loop DoS.
   - Verifies `nxt_hdr == 44`, `header_len = l4_offset + 8u`, `ip_end = 54u + ipv6_plen`, `physical_length >= ip_end`, `header_len < ip_end`, `payload_len > 0`, and `offset_bytes + payload_len <= 65535u`.

2. **Spatial Hashing & 8-Way Linear Probing:**
   - Computes `mix = ipv6_src[0] ^ ipv6_src[1] ^ ipv6_dst[0] ^ ipv6_dst[1] ^ frag_id` and `hash = static_cast<uint32_t>(mix ^ (mix >> 32)) & (MaxConcurrentFrags - 1)`.
   - Probes 8 slots (`(hash + i) & (MaxConcurrentFrags - 1)`):
     - Matches active, non-expired (`now >= first_active_ts && now - first_active_ts <= 30000`) entries by `(frag_id, src_ip[0..1], dst_ip[0..1])`.
     - Reclaims inactive or expired slots by zeroing `offsetof(frag_entry, buffer)` bytes and copying up to 128 bytes of the unfragmentable header into `slot.original_header`.

3. **Two-Pass Check-Then-Set Overlap Detection:**
   - Evaluates `presence_mask` across `[start_word, end_word]` before mutating any mask word, preventing partial overlap poisoning if a later word in the span collides.

4. **Contiguity Verification & Reassembly:**
   - Completes only when `total_expected_length > 0 && current_bytes_received == total_expected_length && highest_byte_received == total_expected_length`.
   - Copies `slot.original_header` (`slot.header_len` bytes) and `slot.buffer` (`slot.total_expected_length` bytes) into `reassembled`.
   - Updates `final_hdr->ipv6_plen` to `slot.header_len - 54 + slot.total_expected_length` in network byte order.
   - Restores the Next Header chain: sets `final_hdr->ipv6_nxt = slot.next_header` if `slot.header_len == 54`, or writes `slot.next_header` to `reassembled[slot.header_len - 8]` when prior extension headers exist.

## 4. Public API & Signatures
```cpp
using raw_ipv6_header = raw_tcp_ipv6_frame;

template <size_t MaxConcurrentFrags = 1024>
class alignas(core::CACHE_LINE_SIZE) ip_spatial_defragmenter_ipv6 {
public:
    ip_spatial_defragmenter_ipv6();

    SLAB_HOT raw_ipv6_header* process_fragment(
        const raw_ipv6_header* hdr,
        size_t physical_length,
        uint64_t now) noexcept;
};
```
- **`ip_spatial_defragmenter_ipv6()`**: Zero-initializes all `slots_`.
- **`process_fragment(hdr, physical_length, now)`**: Processes an incoming IPv6 fragment. Returns a pointer to the reassembled `raw_ipv6_header` in `thread_local` storage upon completion, or `nullptr` otherwise.

## 5. Internal Dependencies
- [`slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
- [`slabflux/core/mpsc_pool.hpp`](../../../include/slabflux/core/mpsc_pool.hpp)
- [`slabflux/net/raw_tcp_ipv6_frame.hpp`](../../../include/slabflux/net/raw_tcp_ipv6_frame.hpp)
