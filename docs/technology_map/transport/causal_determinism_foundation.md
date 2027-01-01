# Foundation: Causal Determinism & Bounded Transport State Machines

## 1. Theoretical & Hardware Foundation
In deterministic, zero-allocation transport pipelines, non-determinism arises from unbounded memory growth, partial TCP segment boundaries, protocol smuggling ambiguities, and dangling references across buffer evictions. The `transport` layer enforces deterministic, bounded execution across HTTP/1.1, HTTP/2 (HPACK), JSON, and TCP stream reassembly:

- **Bounded Resumable DFAs**: Both `baremetal_parser` (HTTP/1.1) and `baremetal_json_parser` (JSON) maintain explicit, fixed-size state containers (`http_frame` and `json_frame`) and resume across fragmented buffers via `total_bytes_consumed`. If `total_bytes_consumed > buffer.size()`, both parsers deterministically rebase by resetting state.
- **Protocol Smuggling & Resource Exhaustion Guards**: `baremetal_parser` enforces hard compile-time bounds (`http_frame::MAX_METHOD_SIZE`, `MAX_URI_SIZE`, `MAX_HEADER_FIELD_SIZE`, `MAX_HEADERS`, `MAX_BODY_SIZE`), rejects conflicting or duplicate `Content-Length` and `Transfer-Encoding` headers, and caps chunked accumulation (`accumulated_body_size > http_frame::MAX_BODY_SIZE`).
- **Thread-Local Fixed-Ring Stream Defragmentation**: `tcp_stream_defragmenter` isolates per-connection TCP reassembly into a `thread_local` array of 1024 `session_context<ProtocolState, 524288>` slots (512 KiB each), indexed by `connection_id % 1024`. Compacting `std::memmove` rotations occur only on wrap boundaries, eliminating heap allocations and cross-thread lock contention.
- **Safe Bounded HPACK Decoding**: `hpack_decoder` enforces RFC 7541 dynamic table limits (`max_dynamic_table_size_ <= max_dynamic_table_size_limit_`, 4096 bytes), decodes Huffman strings into a fixed 8192-byte `string_arena_`, guards variable-length integer decoding against overflow and infinite `0x80` continuation loops (`m >= 63`), and copies `header.name` / `header.value` before evicting from `dynamic_table_` to prevent use-after-free bugs.

## 2. Grounding in Codebase
- [`include/slabflux/transport/baremetal_json_parser.hpp`](../../../include/slabflux/transport/baremetal_json_parser.hpp):
  - `baremetal_json_parser::parse`, `json_frame`, `json_token`, `json_parser_state`, `json_status`.
- [`include/slabflux/transport/baremetal_parser.hpp`](../../../include/slabflux/transport/baremetal_parser.hpp):
  - `baremetal_parser::parse`, `parser_status` (`OK`, `INCOMPLETE`, `ERROR`, `CHUNK_READY`), `iequals`, `find_delimiter`, `find_header_key_end`.
- [`include/slabflux/transport/egress_envelope.hpp`](../../../include/slabflux/transport/egress_envelope.hpp):
  - `template <typename ProtocolParser, typename ProtocolState, typename NextHandler, typename InboundEnvelope> class tcp_stream_defragmenter` with `local_registry_` and `on(InboundEnvelope& frame)`.
- [`include/slabflux/transport/hpack.hpp`](../../../include/slabflux/transport/hpack.hpp):
  - `class hpack_decoder` (`decode_integer`, `decode_string`, `decode`, `add_to_dynamic_table`, `evict_from_dynamic_table`), `struct hpack_header`, `struct dynamic_header`.

## 3. References
1. **Lamport, L.** (1978). *Time, clocks, and the ordering of events in a distributed system*. Communications of the ACM. (Causal ordering and deterministic state transitions).
2. **Schneider, F. B.** (1990). *Implementing fault-tolerant services using the state machine approach: A tutorial*. ACM Computing Surveys. (State-machine determinism and input-driven transitions).
3. **Belshe, M., Peon, R., & Thomson, M.** (2015). *RFC 7541: HPACK: Header Compression for HTTP/2*. IETF.
