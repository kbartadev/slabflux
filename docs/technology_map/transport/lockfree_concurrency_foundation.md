# Foundation: Lock-Free & Shared-Nothing Transport Concurrency

## 1. Theoretical & Hardware Foundation

Under high-frequency network ingestion, mutexes and semaphores introduce OS scheduler descheduling latency, while heavily contended atomic Compare-And-Swap (CAS) loops cause Read-For-Ownership (RFO) cache-line invalidation storms across CPU cores.

In the transport parsing and defragmentation layer, SlabFlux avoids cross-thread synchronization on the hot parse path through **shared-nothing thread-local state** and **reentrant stateless parsers**:

- **Thread-Local Session Isolation:** Pinning connection defragmentation buffers and protocol state machines to `thread_local` storage eliminates locks, atomics, and cross-core cache-line bouncing on every incoming packet, provided connections are affinitized to worker threads.
- **Stateless Reentrant Parsers:** Separating parser execution (`static` `parse` functions) from caller-owned state frames (`http_frame`, `json_frame`) allows multiple threads to execute the same parsing code concurrently with zero shared mutable state.
- **Single-Owner Stateful Decoders:** Session-coupled compression state (such as the HTTP/2 HPACK dynamic table and Huffman arena) is encapsulated per decoder instance without internal mutexes, relying on single-thread/connection ownership.

## 2. Grounding in Codebase

Verified in the `slabflux::transport` headers:

- [`include/slabflux/transport/egress_envelope.hpp`](../../../include/slabflux/transport/egress_envelope.hpp)
  - `tcp_stream_defragmenter`: Maintains `static inline thread_local std::array<session_context<ProtocolState, 524288>, 1024> local_registry_{};`, giving each thread an isolated 1024-slot session array (indexed by `connection_id % 1024`) with 512 KiB buffers and zero cross-thread synchronization.
- [`include/slabflux/transport/baremetal_parser.hpp`](../../../include/slabflux/transport/baremetal_parser.hpp)
  - `baremetal_parser`: Exposes `static` `noexcept` methods (`parse`, `iequals`, `find_delimiter`, `find_header_key_end`, `find_two_chars`) operating exclusively on caller-provided `std::string_view` inputs and `http_frame&` state; the internal `dispatch[]` jump table is `static const void* const`.
- [`include/slabflux/transport/baremetal_json_parser.hpp`](../../../include/slabflux/transport/baremetal_json_parser.hpp)
  - `baremetal_json_parser`: Exposes `static json_status parse(std::string_view buffer, json_frame& frame, bool is_eof = false) noexcept`, mutating only the caller-owned `json_frame` and its `json_token* tokens` buffer.
- [`include/slabflux/transport/hpack.hpp`](../../../include/slabflux/transport/hpack.hpp)
  - `hpack_decoder`: Encapsulates per-session `dynamic_table_` (`std::deque<dynamic_header>`) and `string_arena_[8192]` as instance members, with `static bool decode_integer(...) noexcept` for stateless integer decoding.

## 3. References

1. **Herlihy, M.** (1991). *Wait-free synchronization*. ACM Transactions on Programming Languages and Systems (TOPLAS).
2. **Thompson, M., Farley, D., Barker, M., Gee, P., & Stewart, A.** (2011). *The LMAX Disruptor: High performance alternative to bounded queues for exchanging data between concurrent threads*. LMAX Exchange.
3. **Mellor-Crummey, P. M., & Scott, M. L.** (1991). *Algorithms for scalable synchronization on shared-memory multiprocessors*. ACM Transactions on Computer Systems (TOCS).
4. **David, T., Guerraoui, R., & Trigonakis, V.** (2013). *Everything you always wanted to know about synchronization but were afraid to ask*. SOSP '13.
