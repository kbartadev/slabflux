# SlabFlux Transport: Stateful Baremetal Parser ([`baremetal_parser.hpp`](../../../include/slabflux/transport/baremetal_parser.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Single-shot HTTP parsers fail or require full-buffer re-scanning when public-internet TCP streams arrive fragmented (including byte-at-a-time Slowloris attacks or chunked transfers), while conventional `switch`-based state machines suffer branch-predictor thrashing and heap-backed header allocations.
- **What It Is For & Where It Fits:** `slabflux::transport::baremetal_parser` is a stateful, resumable HTTP/1.x DFA parser using computed-goto dispatch, AVX-256/AVX-512 delimiter scanning (`slabflux/hw/intrinsics.hpp`), and bounded `Transfer-Encoding: chunked` tracking into an `http_frame` context. In SlabFlux, it serves as the default `ProtocolParser` plugged into `tcp_stream_defragmenter` (including `core::pipeline_lane` and `hft::matrix_nexus`) and `tls_record_extractor` for hostile or fragmented ingress streams.

## 1. Architectural Overview
While `http_avx_parser` provides supreme throughput for contiguous internal networks, the `baremetal_parser` is designed to face the hostile public internet. It is a strictly **Stateful, Resumable Parser** built to handle adversarial TCP fragmentation (e.g., Slowloris DDoS attacks) where an HTTP request might arrive one byte at a time.

## 2. Absolute Resumability
If the parser reaches the end of the TCP buffer in the middle of a token (e.g., `Content-Len`), it yields `parser_status::INCOMPLETE`. It stores its exact `parser_state` and consumed byte offsets in an external `http_frame` context.

When the `tcp_stream_defragmenter` provides the next packet, the parser resumes execution flawlessly without rescanning previously validated bytes.

## 3. Computed Gotos (Threaded Code)
To achieve high performance despite maintaining complex state machinery, `baremetal_parser` discards the standard `switch(state)` paradigm in favor of **Computed Gotos**:

```cpp
static const void* const dispatch[] = {
    &&L_METHOD, &&L_URI, &&L_VERSION, &&L_HEADER_KEY, ...
};
goto *dispatch[(uint8_t)frame.internal_state];
```
This acts as a hardware-level instruction router. By jumping directly to memory addresses containing the execution blocks, it entirely shields the CPU's Branch Predictor from state-machine loop thrashing.

## 4. Chunked Transfer Encoding
Unlike the single-shot parsers, the `baremetal_parser` natively supports `Transfer-Encoding: chunked`.
- It maintains distinct `CHUNK_SIZE` and `CHUNK_DATA` states.
- It tracks `accumulated_body_size` across fragmented deliveries, protecting the backend memory pools from Chunk Accumulation DoS attacks by violently halting if the payload exceeds `MAX_BODY_SIZE`.

## 5. SIMD Integration
Even as a stateful DFA, the parser natively embeds AVX-256 and AVX-512 hardware intrinsics. State transitions are accelerated by feeding the buffer tails into `find_delimiter` and `find_two_chars`, seamlessly blending stream durability with hardware velocity.

## API & Symbols Reference
- `iequals()`
- `find_header_key_end()`
- `key()`

## Internal Dependencies
- [`slabflux/transport/http_frame.hpp`](../../../include/slabflux/transport/http_frame.hpp)
- [`slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)
- [`slabflux/core/wire_frame_lsn.hpp`](../../../include/slabflux/core/wire_frame_lsn.hpp)
- [`slabflux/core/hot_path_alignment.hpp`](../../../include/slabflux/core/hot_path_alignment.hpp)
