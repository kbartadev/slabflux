# Foundation: Kernel Bypass & Zero-Copy Networking

## 1. Theoretical & Hardware Foundation

Standard POSIX socket I/O (`read()`, `recv()`, `epoll`) couples packet ingestion with kernel-space `sk_buff` traversal, syscall transitions, and heap allocations in user-space parsers. To remain compatible with kernel-bypass I/O rings (such as DPDK mbufs or AF_XDP descriptors) as well as shared-memory async I/O (`io_uring`), the transport parsing layer must decouple protocol state machines from the underlying I/O backend and avoid heap allocation or string copying on the hot path:

- **Backend-Agnostic Envelope Adaptation:** Compile-time trait detection (`if constexpr (requires { ... })`) maps heterogeneous inbound descriptors (wire wrappers, zero-copy NIC descriptors, or raw memory descriptors) onto a uniform `(data, length, connection_id)` tuple with zero virtual dispatch overhead.
- **Zero-Copy `std::string_view` Slicing:** Protocol parsers (`baremetal_parser`, `baremetal_json_parser`) operate over contiguous `std::string_view` windows and emit `std::string_view` slices or byte-offset `json_token` descriptors pointing directly into the active stream window, avoiding `std::string` allocations during tokenization.
- **Computed-Goto Resumable DFAs:** Both the HTTP/1.1 parser and the JSON lexer encode state transitions via computed-goto dispatch tables (`static const void* const dispatch[]`), allowing incremental parsing across fragmented network reads (`INCOMPLETE` / `CHUNK_READY`) without recursive call stacks.
- **SIMD-Accelerated Delimiter & Token Scanning:** Wide vector loads (AVX-512, AVX2, SSE2) scan for delimiters (`' '`, `'\r'`, `'\n'`, `':'`, `'"'`, `'\\'`) and validate RFC HTTP header token characters (`[33..126]`) in parallel.

## 2. Grounding in Codebase

Verified in the `slabflux::transport` headers:

- [`include/slabflux/transport/egress_envelope.hpp`](../../../include/slabflux/transport/egress_envelope.hpp)
  - `tcp_stream_defragmenter<ProtocolParser, ProtocolState, NextHandler, InboundEnvelope>`:
    - Extracts `(incoming_data, incoming_length, connection_id)` at compile time via `if constexpr` across three descriptor shapes: `frame.data`/`frame.payload_length`/`frame.connection_id` (wire wrapper), `frame.payload()`/`frame.size()`/`frame.session_index()` (zero-copy descriptor), and `frame.ptr()`/`frame.length()`/`frame.id()` (raw memory descriptor).
    - Appends incoming bytes into a per-session 512 KiB buffer (`session_context<ProtocolState, 524288>`) and drives `ProtocolParser::parse(stream_window, ctx.protocol_state)` in a zero-copy `std::string_view` loop.
- [`include/slabflux/transport/baremetal_parser.hpp`](../../../include/slabflux/transport/baremetal_parser.hpp)
  - `parser_status` (`OK`, `INCOMPLETE`, `ERROR`, `CHUNK_READY`) and `baremetal_parser`:
    - `find_delimiter` uses AVX-512 (`_mm512_loadu_si512`, `_mm512_cmpeq_epi8_mask`), AVX2 (`_mm256_loadu_si256`, `_mm256_cmpeq_epi8`, `_mm256_movemask_epi8`), and SSE2 (`_mm_loadu_si128`, `_mm_cmpeq_epi8`, `_mm_movemask_epi8`) with scalar tail fallback.
    - `find_header_key_end` combines `':'`/`'\n'` delimiter search with `[33..126]` token validation in AVX2/SSE2.
    - `parse(std::string_view buffer, http_frame& frame) noexcept` uses a computed-goto `dispatch[]` table, fused AVX-512/AVX2 request-line and header-line fast paths, and `std::string_view` slicing into `http_frame`.
- [`include/slabflux/transport/baremetal_json_parser.hpp`](../../../include/slabflux/transport/baremetal_json_parser.hpp)
  - `json_token`, `json_parser_state`, `json_status` (`OK`, `INCOMPLETE`, `ERROR`), `json_frame`, and `baremetal_json_parser::parse`:
    - Resumable computed-goto lexer writing `json_token` offsets into a caller-supplied `json_token* tokens` array, using `json::find_string_delimiter` for SIMD string scanning.
- [`include/slabflux/transport/hpack.hpp`](../../../include/slabflux/transport/hpack.hpp)
  - `hpack_decoder`, `hpack_header`, `dynamic_header`:
    - Decodes RFC 7541 HPACK integer/string fields into `std::vector<hpack_header>` using a fixed `char string_arena_[8192]` for Huffman-decoded strings (`hpack_huffman::huffman_tree`) and non-allocating `std::string_view` slices for uncompressed literals; dynamic table entries are stored in `std::deque<dynamic_header>` with explicit `std::string` copies in `add_to_dynamic_table` to prevent use-after-free during eviction.

## 3. References

1. **Mogul, J. C., & Ramakrishnan, K. K.** (1997). *Eliminating receive livelock in an interrupt-driven kernel*. ACM Transactions on Computer Systems (TOCS).
2. **Honda, N., Huici, F., Raiciu, C., & Handley, M.** (2014). *mTCP: a Highly Scalable User-level TCP Stack for Multicore Systems*. USENIX NSDI.
3. **Axboe, J.** (2019). *Efficient IO with io_uring*. Kernel.org.
4. **Jacobson, V.** (2006). *Speeding up networking*. Linux Plumbers Conference.
