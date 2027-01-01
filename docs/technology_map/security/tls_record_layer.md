# SlabFlux Security: TLS Record Layer ([`slabflux/security/tls_record_layer.hpp`](../../../include/slabflux/security/tls_record_layer.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Conventional TLS termination copies payloads across multiple socket and decryption buffers, scatters per-connection state across heap allocations (causing TLB misses at high connection counts), and couples record framing to blocking I/O. At scale, TLB thrashing and extra memory copies dominate per-packet latency.
- **What It Is For & Where It Fits:** `tls_record_layer.hpp` sits between `net::tcp_gateway` (Layer 4 TCP byte streams) and a downstream `PlaintextDefragmenter` (Layer 7 plaintext parser). It pre-allocates `tls_session_block` entries in a 2 MB HugePage-backed `tls_crypto_registry` (falling back to standard anonymous `mmap`), frames incoming streams via `tls_record_extractor`, drives `tls_handshake_machine` over `net::virtual_tcp_socket`, and decrypts application records in place using `aes_gcm_hardware` before forwarding plaintext frames downstream.

## 1. Architectural Overview
Namespace: `slabflux::security`

`tls_record_layer.hpp` implements the pipeline middlebox connecting Layer 4 TCP byte streams to Layer 7 plaintext parsers (`PlaintextDefragmenter`). It defragments TLS 1.3 records across TCP MTU boundaries, drives the TLS 1.3 handshake state machine, performs zero-allocation in-place AES-GCM decryption, and handles periodic ticket/key rotation.

- **Role in SlabFlux**: Terminates TLS 1.3 record framing and encryption between `net::tcp_gateway` and downstream L7 defragmenters.
- **Execution & Memory Model**: Pre-allocates up to `MaxConnections` (default `1,048,576`) `tls_session_block` entries in 2 MB HugePages (`MAP_HUGETLB | MAP_HUGE_2MB`, falling back to standard anonymous `mmap` if HugePages are unavailable) to minimize TLB misses on session lookups. Record decryption mutates the reassembly buffer in place to avoid extra copies.
- **Concurrency Model**: Designed for single-threaded / core-pinned reactor execution per `tls_record_layer` instance; `on_temporal()` maintains a `static uint64_t last_vault_sweep` local variable for periodic `tls_ticket_vault` scavenging.

## 2. Data Structures, Memory Layout & Alignment
- `struct alignas(128) tls_session_block`:
  - `tls_session_keys keys` — active symmetric traffic keys and sequence counters (`client_write_key`, `client_write_iv`, `client_seq`, `active`).
  - `tls_handshake_context hs_ctx` — TLS 1.3 handshake state (`state`, `is_server`, `remote_ipv4`, `last_ticket_ms`, `last_key_update_ms`).
  - `uint32_t rx_buffer_len{0}` — current valid byte count in `rx_buffer`.
  - `alignas(64) char rx_buffer[16384 + 256]` — per-session TCP stream reassembly buffer sized for the maximum RFC 8446 TLS record payload plus overhead (16,640 bytes), 64-byte aligned.
- `template <std::size_t MaxConnections = 1048576> class alignas(64) tls_crypto_registry`:
  - `tls_session_block* sessions_{nullptr}` — `mmap`-backed contiguous array of `MaxConnections` session blocks.
  - `std::size_t pool_size_{0}` — total mapped byte size (`MaxConnections * sizeof(tls_session_block)`).
- `template <typename PlaintextDefragmenter> class alignas(64) tls_record_layer`:
  - `tls_crypto_registry<>& registry_` — reference to the shared session registry.
  - `PlaintextDefragmenter& downstream_l7_` — reference to the downstream L7 plaintext consumer.
  - `net::virtual_tcp_socket* bound_socket_{nullptr}` — optional bound virtual TCP socket for handshake egress, PSK retrieval, and connection closure.

## 3. Algorithms, Concurrency & Invariants
- **Session Registry Allocation (`tls_crypto_registry`)**:
  - Constructor attempts `::mmap` with `PROT_READ | PROT_WRITE` and `MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE | MAP_HUGETLB | MAP_HUGE_2MB`. On `MAP_FAILED`, retries without `MAP_HUGETLB | MAP_HUGE_2MB`; if that also fails, throws `std::bad_alloc`.
  - `get_session(conn_id)` indexes via `sessions_[conn_id % MaxConnections]`.
- **TCP Stream Defragmentation (`on`)**:
  - Copies up to `sizeof(session.rx_buffer) - session.rx_buffer_len` bytes from `frame.data` into `session.rx_buffer`; returns `false` if `to_copy == 0` (buffer overflow guard).
  - Loops `tls_record_extractor::parse()` over `session.rx_buffer`:
    - `OK`: dispatches `process_record(ev)` and advances `offset += ev.total_bytes_consumed`.
    - `INCOMPLETE`: breaks to wait for the next TCP segment.
    - `ERROR`: closes `bound_socket_` (if non-null) and returns `false`.
  - Shifts any trailing partial record bytes to the front of `session.rx_buffer` with `__builtin_memmove` and updates `session.rx_buffer_len`.
- **Record Processing (`process_record`)**:
  - **Outer Handshake (`content_type == 22`)**: If `bound_socket_` is set, populates `hs_ctx.remote_ipv4` and stores any pending PSK into `tls_ticket_vault`, then calls `tls_handshake_machine::process_handshake` using a 4096-byte `alignas(64)` stack scratch buffer. Closes `bound_socket_` on `tls_handshake_state::FAILED`, or sends generated handshake bytes if `written > 0`. Returns `false`.
  - **Outer Application Data (`content_type == 23`)**: Requires `session.keys.active == true`. Decrypts `ev.ciphertext` in place via `aes_gcm_hardware::decrypt_in_place` using `client_write_key`, `client_write_iv`, and post-incremented `client_seq++`. Returns `false` if `plaintext_len == 0` (authentication/decryption failure).
  - **TLS 1.3 Inner Content Type**: Reads `in_out_target[plaintext_len - 1]`:
    - `23` (Application Data): forwards `inbound_stream_frame{in_out_target, plaintext_len - 1, ev.connection_id}` to `downstream_l7_.on(pt_frame)`.
    - `22` (Encrypted Handshake): feeds `std::string_view(in_out_target, plaintext_len - 1)` into `tls_handshake_machine::process_handshake`, closing on `FAILED` or sending `egress_scratch` if `written > 0`.
- **Temporal Maintenance (`on_temporal`)**:
  - For `ESTABLISHED` connections:
    - If `is_server`, generates and sends a `NewSessionTicket` every `3,600,000` ms (1 hour) via a stack-local `net::virtual_tcp_socket(&tcb)`.
    - Generates and sends a `KeyUpdate` (`update_requested = 1`) every `86,400,000` ms (24 hours).
  - Every `> 10,000` ms, invokes `tls_ticket_vault::scavenge()` and `tls_ticket_vault::sweep_expired()`.
  - If `downstream_l7_` satisfies `requires { downstream_l7_.on_temporal(conn_id, current_time_ms, tcb); }`, forwards the temporal tick downstream.

## 4. Public API & Signatures
```cpp
namespace slabflux::security {

struct alignas(128) tls_session_block {
    tls_session_keys keys;
    tls_handshake_context hs_ctx;
    uint32_t rx_buffer_len{0};
    alignas(64) char rx_buffer[16384 + 256];
};

template <std::size_t MaxConnections = 1048576>
class alignas(64) tls_crypto_registry {
public:
    tls_crypto_registry();
    ~tls_crypto_registry();
    SLAB_FORCE_INLINE tls_session_block& get_session(uint32_t conn_id) noexcept;
};

template <typename PlaintextDefragmenter>
class alignas(64) tls_record_layer {
public:
    tls_record_layer(tls_crypto_registry<>& reg, PlaintextDefragmenter& downstream);
    void bind_socket(net::virtual_tcp_socket* sock) noexcept;
    SLAB_HOT void on_temporal(uint32_t conn_id, uint64_t current_time_ms,
                              net::tcp_transmission_control_block& tcb) noexcept;
    SLAB_HOT bool process_record(tls_record_event& ev) noexcept;
    SLAB_HOT bool on(const net::tcp_gateway<PlaintextDefragmenter>::inbound_stream_frame& frame) noexcept;
};

} // namespace slabflux::security
```

## 5. Internal Dependencies
- [`slabflux/security/tls_record_extractor.hpp`](../../../include/slabflux/security/tls_record_extractor.hpp)
- [`slabflux/security/aes_gcm_hardware.hpp`](../../../include/slabflux/security/aes_gcm_hardware.hpp)
- [`slabflux/platform/os.hpp`](../../../include/slabflux/platform/os.hpp)
- [`slabflux/net/tcp_gateway.hpp`](../../../include/slabflux/net/tcp_gateway.hpp)
- [`slabflux/net/virtual_tcp_socket.hpp`](../../../include/slabflux/net/virtual_tcp_socket.hpp)
- [`slabflux/security/tls_handshake_machine.hpp`](../../../include/slabflux/security/tls_handshake_machine.hpp)
