# SlabFlux Security: TLS Record Extractor ([`slabflux/security/tls_record_extractor.hpp`](../../../include/slabflux/security/tls_record_extractor.hpp))

## Background & Purpose
- **Why It Exists (The Problem):** Naive TLS record parsers allocate temporary buffers, copy ciphertext out of the TCP reassembly window, or use stateful stream abstractions that add heap churn and cache pollution on every incoming record.
- **What It Is For & Where It Fits:** `tls_record_extractor.hpp` provides a stateless, zero-copy TLS 1.3 record framer (`tls_record_extractor::parse`) that validates the 5-byte TLS record header, enforces the RFC 8446 maximum record size (`16384 + 256` bytes), and populates a `tls_record_event` whose `ciphertext` `std::string_view` aliases the caller's reassembly window. It is invoked by `tls_record_layer::on()` to slice raw TCP byte-stream windows into discrete records for decryption or handshake processing.

## 1. Architectural Overview
Namespace: `slabflux::security`

`tls_record_extractor.hpp` implements a zero-copy parser that frames TLS 1.3 records from raw TCP byte-stream windows.

- **Role in SlabFlux**: Invoked by `tls_record_layer::on()` to extract individual TLS record headers and ciphertext slices from the per-session TCP reassembly buffer.
- **Execution & Memory Model**: Zero-allocation; populates a `tls_record_event` whose `ciphertext` `std::string_view` points directly into the caller's `window` buffer.
- **Concurrency Model**: Stateless parser (`tls_record_extractor::parse`) operating on caller-owned `window` and `tls_record_event` instances.

## 2. Data Structures, Memory Layout & Alignment
- `struct tls_record_event`:
  - `uint32_t connection_id{0}` — logical connection identifier.
  - `uint8_t content_type{0}` — TLS outer record content type (e.g., `22` for Handshake, `23` for Application Data).
  - `uint16_t version{0}` — TLS legacy record version in host byte order (e.g., `0x0303`).
  - `std::string_view ciphertext` — non-owning view of the record payload following the 5-byte TLS record header.
  - `size_t total_bytes_consumed{0}` — total record size on the wire (`5 + ciphertext.size()`).
- `struct tls_record_extractor`:
  - Stateless parser struct with a single `static SLAB_HOT` method `parse()`.

## 3. Algorithms, Concurrency & Invariants
- **Record Framing (`tls_record_extractor::parse`)**:
  1. **Header Availability**: If `window.size() < 5`, returns `transport::parser_status::INCOMPLETE`.
  2. **Length Extraction**: Reads bytes `[3..4]` as a big-endian `uint16_t` via `core::endian::network_to_host16`.
  3. **Payload Availability**: If `window.size() < 5u + length`, returns `transport::parser_status::INCOMPLETE`.
  4. **RFC 8446 Record Size Bound**: If `length > 16384 + 256` (16,640 bytes), returns `transport::parser_status::ERROR`.
  5. **Event Population**: Sets `out_event.content_type = window[0]`, `out_event.version` from bytes `[1..2]` (`network_to_host16`), `out_event.ciphertext` to `window[5 .. 5 + length)`, and `out_event.total_bytes_consumed = 5 + length`. Returns `transport::parser_status::OK`.
- **Invariants**:
  - `out_event.ciphertext` aliases `window.data()`; the backing buffer must remain valid while `out_event` is processed (for example, during in-place AES-GCM decryption in `tls_record_layer`).
  - `reset()` clears `total_bytes_consumed`, `content_type`, and `ciphertext` (leaves `connection_id` and `version` untouched).

## 4. Public API & Signatures
```cpp
namespace slabflux::security {

struct tls_record_event {
    uint32_t connection_id{0};
    uint8_t  content_type{0};
    uint16_t version{0};
    std::string_view ciphertext;
    size_t total_bytes_consumed{0};

    void reset() noexcept;
};

struct tls_record_extractor {
    static SLAB_HOT transport::parser_status parse(std::string_view window,
                                                   tls_record_event& out_event) noexcept;
};

} // namespace slabflux::security
```

## 5. Internal Dependencies
- [`slabflux/transport/baremetal_parser.hpp`](../../../include/slabflux/transport/baremetal_parser.hpp)
- [`slabflux/core/endian.hpp`](../../../include/slabflux/core/endian.hpp)
