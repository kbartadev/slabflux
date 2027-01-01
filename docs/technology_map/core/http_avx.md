# SlabFlux Transport: HTTP AVX Parser ([`http_avx.hpp`](../../../include/slabflux/transport/http_avx.hpp))

## 1. Architectural Overview
Conventional HTTP parsers scan input bytes linearly using scalar branch loops (`if (c == '\n')`) and allocate `std::string` objects per header and path segment, destroying CPU branch-predictor performance and creating heap allocation jitter and CPU-exhaustion vectors on high-throughput gateways. To eliminate this overhead, `http_avx_parser` in `slabflux::transport` evaluates HTTP REST/WebSocket payloads using 256-bit AVX2 vector comparisons and hardware `tzcnt` bit-scanning to locate delimiters in parallel and populate zero-copy `std::string_view` fields over pre-aligned buffers. Sitting downstream of network gateway buffers (such as `demux_gateway` raw buffers), it flattens the parsing tree to achieve nanosecond-scale latencies while enforcing strict header/payload bounds and branchless chunked-encoding rejection before dispatching requests.

## 2. Hardware-Accelerated ASCII Processing
The parser relies on 256-bit wide hardware vector instructions to ingest chunks of network payload:
- **O(1) Whitespace/Newline Resolution**: It loads 32 characters of the HTTP request into a `__m256i` register. Using `_mm256_cmpeq_epi8`, it instantly identifies the position of spaces and newlines across the entire block.
- **Hardware Trailing Zeros (`tzcnt`)**: The resulting byte mask is fed directly into the CPU's Trailing Zero Count hardware, identifying the exact string lengths without iterating.

## 3. Zero-Copy String Views
The `http_request` struct fundamentally avoids `std::string` heap allocations.
- Every header and path variable is natively mapped to a `std::string_view`.
- The parser simply maps these views directly over the raw, pre-aligned `raw_buffer` injected from the `demux_gateway`.

## 4. Algorithmic Security Constraints
To prevent deterministic execution timeouts caused by malicious actors (e.g., HTTP DoS attacks):
- **Chunked Encoding Rejection**: The parser executes a branchless case-insensitive comparison (`iequals`) against "Transfer-Encoding". If chunked data is detected, it terminates parsing instantly, preserving the compute budget.
- **Hard Bounds**: Headers are strictly capped (`MAX_HEADERS = 16`), and payloads are constrained to cache-aligned 1024-byte chunks, eradicating Buffer Overflow and CPU saturation vectors.

## API & Symbols Reference
- `icontains()`
- `find_char()`
- `find_two_chars()`
- `this_key()`
- `key()`
- `value()`

## Internal Dependencies
- [`slabflux/hw/intrinsics.hpp`](../../../include/slabflux/hw/intrinsics.hpp)
- [`slabflux/core.hpp`](../../../include/slabflux/core.hpp)
- [`slabflux/transport/http.hpp`](../../../include/slabflux/transport/http.hpp)
