# SlabFlux Transport: HPACK ([`slabflux/transport/hpack.hpp`](../../../include/slabflux/transport/hpack.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Naive HTTP/2 HPACK decoders allocate heap strings for every header and Huffman-decoded field, risk integer-overflow or infinite-loop vulnerabilities on malformed variable-length integers (CVE-2016-1581), and can suffer use-after-free bugs if a newly indexed header references a dynamic-table entry that is simultaneously evicted.
- **What It Is For & Where It Fits:** `slabflux::transport::hpack_decoder` implements RFC 7541 header decompression for HTTP/2 `HEADERS` and `CONTINUATION` payloads using a `constexpr` 61-entry static table, a bounded `dynamic_table_`, an 8192-byte member `string_arena_` for Huffman strings, and zero-copy `std::string_view` slices for raw literals. It is owned per-connection by `http2_parser` in `slabflux::transport` / `slabflux::net`.

## 1. Architectural Overview
- **Namespace**: `slabflux::transport`
- **Role in SlabFlux**: Stateful HPACK decoder (`hpack_decoder`) implementing RFC 7541 HTTP/2 header compression for `HEADERS` and `CONTINUATION` frame payloads.
- **Execution & Memory Model**: Uses a `constexpr` 61-entry static table (plus index 0 sentinel), a `std::deque<dynamic_header>` dynamic table for session-specific headers, and a fixed 8192-byte stack/member `string_arena_` buffer for Huffman-decoded strings. Non-Huffman string literals are returned as zero-copy `std::string_view` slices directly into the input buffer.
- **Concurrency Model**: Stateful per-connection instance; not thread-safe across concurrent threads without external synchronization (each HTTP/2 connection owns its own `hpack_decoder`).

## 2. Data Structures, Memory Layout & Alignment
- `struct hpack_header`:
  - `std::string_view name`
  - `std::string_view value`
- `struct dynamic_header`:
  - `std::string name`
  - `std::string value`
- `class hpack_decoder`:
  - `static constexpr hpack_header static_table[62]`: RFC 7541 Appendix A static table (index `0` is an invalid `{}` entry; indices `1..61` hold standard pseudo-headers and header fields).
  - `std::deque<dynamic_header> dynamic_table_`: FIFO-evicted dynamic header table (new entries pushed to front, oldest evicted from back).
  - `size_t dynamic_table_size_{0}`: Current accounted byte size of the dynamic table (each entry costs `name.size() + value.size() + 32` per RFC 7541).
  - `size_t max_dynamic_table_size_{4096}`: Active maximum dynamic table size.
  - `size_t max_dynamic_table_size_limit_{4096}`: Upper bound for dynamic table size updates.
  - `char string_arena_[8192]`: Fixed-size arena for materializing Huffman-decoded strings during a single `decode()` pass.
  - `size_t arena_offset_{0}`: Current write cursor within `string_arena_`, reset at the start of each `decode()` call.

## 3. Algorithms, Concurrency & Invariants
- **Variable-Length Integer Decoding (`decode_integer`, RFC 7541 §5.1)**:
  - Validates `!buffer.empty()` and `1 <= prefix_bits <= 8`.
  - Extracts the `prefix_bits`-wide prefix. If `< mask`, returns immediately.
  - Otherwise consumes continuation bytes (`0x80` MSB flag) with explicit overflow and infinite-loop protection (CVE-2016-1581 guard: rejects `m >= 63`, `m >= 56 && low > (UINT64_MAX >> m)`, and `value > UINT64_MAX - add`).
- **String Literal Decoding (`decode_string`, RFC 7541 §5.2)**:
  - Reads the 1-bit Huffman flag (`buffer[0] & 0x80`) and 7-bit string length.
  - If `huffman` is set, traverses `hpack_huffman::huffman_tree` bit-by-bit (MSB first), emitting decoded characters (`~node` when `node < 0`) into `string_arena_` and returning `false` if `arena_offset_ >= sizeof(string_arena_)`. Returns a `std::string_view` into `string_arena_`.
  - If `huffman` is clear, returns a zero-copy `std::string_view` slice of `buffer`.
- **Header Block Decoding (`decode`)**:
  - Resets `arena_offset_ = 0` at the beginning of each call.
  - Dispatches on the leading bit pattern of each representation:
    - `1xxxxxxx`: Indexed Header Field (7-bit prefix index).
    - `01xxxxxx`: Literal Header Field with Incremental Indexing (6-bit prefix; inserts into `dynamic_table_`).
    - `0000xxxx`: Literal Header Field without Indexing (4-bit prefix).
    - `0001xxxx`: Literal Header Field Never Indexed (4-bit prefix).
    - `001xxxxx`: Dynamic Table Size Update (5-bit prefix; rejects `size > max_dynamic_table_size_limit_`, updates `max_dynamic_table_size_`, and calls `evict_from_dynamic_table()`).
- **Use-After-Free Mitigation (`add_to_dynamic_table`)**:
  - Copies `header.name` and `header.value` into local `std::string` objects (`safe_name`, `safe_value`) *before* evicting entries from `dynamic_table_`. This prevents dangling `std::string_view` references when a newly inserted header references a name or value from an entry about to be evicted.
  - If `entry_size > max_dynamic_table_size_`, clears `dynamic_table_` and sets `dynamic_table_size_ = 0` per RFC 7541 §4.4.

## 4. Public API & Signatures
```cpp
namespace slabflux::transport {
    struct hpack_header {
        std::string_view name;
        std::string_view value;
    };

    struct dynamic_header {
        std::string name;
        std::string value;
    };

    class hpack_decoder {
    public:
        static bool decode_integer(std::string_view& buffer, uint8_t prefix_bits, uint64_t& out_value) noexcept;
        bool decode_string(std::string_view& buffer, std::string_view& out_str);
        bool decode(std::string_view buffer, std::vector<hpack_header>& out_headers);
    };
}
```
- `decode_integer(std::string_view& buffer, uint8_t prefix_bits, uint64_t& out_value) noexcept`: Decodes an RFC 7541 variable-length integer, advancing `buffer` on success; returns `false` on incomplete input, invalid `prefix_bits`, or integer overflow.
- `decode_string(std::string_view& buffer, std::string_view& out_str)`: Decodes an RFC 7541 string literal (raw or Huffman-encoded), advancing `buffer`; returns `false` on truncated input or `string_arena_` exhaustion.
- `decode(std::string_view buffer, std::vector<hpack_header>& out_headers)`: Decodes a complete HPACK header block into `out_headers`; returns `false` on any malformed representation, out-of-range index, or oversized table update.

## 5. Internal Dependencies
- [`slabflux/transport/hpack_huffman.hpp`](../../../include/slabflux/transport/hpack_huffman.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
