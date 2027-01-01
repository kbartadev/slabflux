# SLABFLUX Transport Technology Map: Index

**Why it exists:** Standard network parsers and serializers rely on heap-allocated AST/DOM trees, `std::string` concatenation, and blocking socket I/O, which introduce unbounded latency spikes and allocation jitter. The `transport` subsystem provides zero-allocation, resumable Layer-4/5 stream reassembly and Layer-7 HTTP/1.1, HTTP/2, and JSON parsers and producers.

**How it fits into SlabFlux:** Stateless stream policies (`tcp_stream_session`, `egress_envelope`, `http_suite`) bridge inbound demuxer frames with per-session `session_context` arenas, drive resumable or SIMD-accelerated parsers (`baremetal_parser`, `http_avx_parser`, `http2_parser`, `baremetal_json_parser`), and serialize outbound responses directly into pre-allocated buffers (`http_producer`, `json_producer`) or MTU-sliced `tcp_stream_fragmenter` batches.

## 1. HTTP & JSON Parsers
- [Baremetal HTTP Parser](./baremetal_parser.md) — Stateful, resumable HTTP/1.1 DFA parser built to survive arbitrary TCP fragmentation and Slowloris-style partial reads.
- [HTTP AVX Parser](./http_avx_parser.md) | [Foundation](./http_avx_parser_foundation.md) — Computed-goto HTTP/1.1 parser accelerated by multi-tier SIMD (AVX-512, AVX2, SSE2, scalar fallback).
- [HTTP Parser](./http_parser.md) — Single-shot, stateless HTTP/1.1 DFA parser (`http.hpp`) producing zero-copy `std::string_view` slices in `http_request_event`.
- [Baremetal JSON Parser](./baremetal_json_parser.md) | [Foundation](./baremetal_json_parser_foundation.md) — Resumable computed-goto JSON DFA emitting structural offsets into a flat `json_token` tape without DOM allocation.

## 2. Producers & SIMD Utilities
- [HTTP Producer](./http_producer.md) | [Foundation](./http_producer_foundation.md) — In-place, zero-allocation HTTP/1.1 and HTTP/2 (`http_producer`, `http2_producer`) response serializers.
- [JSON Producer](./json_producer.md) | [Foundation](./json_producer_foundation.md) — Direct-to-buffer RFC 8259 JSON serializer (`json_producer`) writing into caller-supplied `char* SLAB_RESTRICT` memory.
- [JSON SIMD Utilities](./json_simd_utils.md) | [Foundation](./json_simd_utils_foundation.md) — Stateless SIMD string scanner (`find_string_delimiter`) locating `"`, `\`, and control bytes (`< 32`).

## 3. Cross-Cutting Foundations
- [Causal Determinism Foundation](./causal_determinism_foundation.md) — Bounded-memory, smuggling-resistant state-machine invariants across the transport layer.
- [Kernel Bypass Foundation](./kernel_bypass_foundation.md) — Compatibility with DPDK mbufs, `AF_XDP` rings, and zero-copy user-space ingress/egress buffers.
- [Lock-Free Concurrency Foundation](./lockfree_concurrency_foundation.md) — Shared-nothing, per-session execution principles eliminating mutexes and contended CAS loops.

## Source-Aligned Header Docs
- [Egress Envelope Docs](./egress_envelope.md) — Stateless L4/L5 stream defragmenter (`tcp_stream_defragmenter`) reassembling inbound bursts into complete application frames.
- [HPACK Docs](./hpack.md) — Stateful RFC 7541 HPACK header decoder (`hpack_decoder`) for HTTP/2 `HEADERS` and `CONTINUATION` payloads.
- [HPACK Huffman Docs](./hpack_huffman.md) — Compile-time static Huffman code table and binary decode tree (RFC 7541 Appendix B) used by `hpack_decoder`.
- [HTTP/2 Frame Parser Docs](./http2_frame_parser.md) — Stateless, zero-allocation 9-octet HTTP/2 binary frame header parser and RFC 7540 type/flag definitions.
- [HTTP/2 Parser Docs](./http2_parser.md) — Binary HTTP/2 multiplexed stream state machine transcoding frames into universal HTTP event structures.
- [HTTP Suite Docs](./http_suite.md) — `core::demuxer`-compatible `tcp_stream_session` handler reassembling `raw_tcp_frame` bursts and dispatching `http_frame` requests.
- [Session Context Docs](./session_context.md) — Protocol-agnostic, `alignas(64)` L4/L5 session container holding a fixed byte arena, cursors, and opaque `ProtocolState`.
- [TCP Stream Session Docs](./tcp_stream_session.md) — Stateless L4/L5 stream execution policy managing buffer compaction, incremental parsing, and `BusinessHandler::on_request`.

## Additional Components
- [HTTP Frame Docs](./http_frame.md) — Cache-line-aligned, zero-copy `http_frame` contract and resumable parser state structure.
- [TCP Stream Fragmenter Docs](./tcp_stream_fragmenter.md) — Outbound L7 stream slicer breaking payloads into 1460-byte `raw_egress_packet` batches for `push_batch` or `try_push` conduits.
