# Network, Protocol & Runtime Security Hardening

This document records the exploit classes audited, fixed, and regression-tested in SlabFlux (`origin/main`, verified under Clang ASan + UBSan and GCC).

> **Honest Scope:** No userspace TCP/UDP stack is equivalent to the full Linux kernel network stack or provably exploit-free. Live wire conformance (`packetdrill`), dedicated-NIC `B05` (`DPDK` / `AF_XDP`) testing, multi-day OSS-Fuzz campaigns, and an independent third-party security audit are still required before exposing any custom stack to untrusted public networks.

---

## 1. Audited & Tested Exploit Mitigations

| Exploit / CVE Class | Component | Mitigation Implemented | Regression Test |
| :--- | :--- | :--- | :--- |
| **IPv4 FragmentSmack / Teardrop / Underflow** (`CVE-2018-5391`) | [`ip_spatial_defragmenter.hpp`](../include/slabflux/net/ip_spatial_defragmenter.hpp) | Bounds guard (`physical_length >= 34`), `IHL >= 5` check, `ip_len >= header_len` underflow guard, `header_len + offset + payload <= 65535`, RFC 791 4-tuple matching (`src_ip`, `dst_ip`, `ip_id`, `protocol`), CRC32 hash scattering, non-expired active-slot check (`<= 30000`), bitmask overlap rejection | [`verify_net_exploits.cpp`](../tests/net/verify_net_exploits.cpp) |
| **IPv6 Fragmentation DoS / Mask Poisoning / Unaligned UB** (`CVE-2018-5390`) | [`ip_spatial_defragmenter_ipv6.hpp`](../include/slabflux/net/ip_spatial_defragmenter_ipv6.hpp), [`tcp_gateway.hpp`](../include/slabflux/net/tcp_gateway.hpp) | `physical_length >= 54` guard, unsigned `uint8_t` extension-header length (fixes `255` -> `-1` infinite loop in both defragmenter and `tcp_gateway`), 8-hop & `128 B` header bounds, IPv6 Land attack & UDPv6 zero-checksum (`RFC 8200 §8.1`) drops, `std::memcpy` for unaligned fields, two-pass `presence_mask` | [`verify_net_exploits.cpp`](../tests/net/verify_net_exploits.cpp) |
| **TCP OOO Matrix Overlap / Sequence Wrap / Saturation** | [`tcp_spatial_ooo_matrix.hpp`](../include/slabflux/net/tcp_spatial_ooo_matrix.hpp) | Clamped wrapped `rem_len` to `WINDOW_SIZE` in `insert_mbuf()` and `extract_contiguous_mbuf()`, O(1) slot saturation reset without leaking `rte_mbuf`s, 32-bit wrap-safe sequence arithmetic | [`verify_net_exploits.cpp`](../tests/net/verify_net_exploits.cpp) |
| **RFC 5961 Challenge ACK, Blind RST & Blind ACK / CWND Wrap** (`CVE-2016-5696`, `CVE-2004-0230`) | [`tcp_flow_engine.hpp`](../include/slabflux/net/tcp_flow_engine.hpp) | `trigger_challenge_ack()` rate-limits challenge ACKs to 2 per ~1 s hysteresis window; out-of-window `RST`s dropped silently; future `ACK` (`> snd_nxt`) ignored; Fast Recovery `cwnd` guarded against `uint32_t` wrap | [`verify_net_exploits.cpp`](../tests/net/verify_net_exploits.cpp) |
| **TCP SACK/MSS Exhaustion, PAWS, Option `len=0` DoS, Land/Martian Spoofing & Flag Scans** (`CVE-2019-11477`, `CVE-2019-11478`, `CVE-2019-11479`, `CVE-1999-0016`, `CVE-1999-0186`, `RFC 7323`) | [`tcp_flow_engine.hpp`](../include/slabflux/net/tcp_flow_engine.hpp), [`tcp_gateway.hpp`](../include/slabflux/net/tcp_gateway.hpp) | Clamps `remote_mss >= 536` and `snd_wscale <= 14`, breaks on malformed TCP option `len < 2`, rejects blind/malformed SACK blocks & stale PAWS timestamps, drops `src_ip==dst_ip` (IPv4/IPv6 Land), loopback/multicast/broadcast source IPs, Port 0, `SYN+FIN`, NULL/XMAS flags | [`verify_net_exploits.cpp`](../tests/net/verify_net_exploits.cpp) |
| **Etherleak Frame Padding Info Leak** (`CVE-2003-0001`) | [`tcp_flow_engine.hpp`](../include/slabflux/net/tcp_flow_engine.hpp) | Exact `std::memset(..., 0, 60 - total_len)` on short frames (`< 60 B`) without overrunning byte 60; `IHL >= 20` and `data_offset >= 5` clamps | [`verify_net_exploits.cpp`](../tests/net/verify_net_exploits.cpp) |
| **SYN Flood & Cookie Forgery / Replay** (`RFC 4987`) | [`tcp_syn_cookie.hpp`](../include/slabflux/net/tcp_syn_cookie.hpp) | Atomic `is_seeded` initialization, AES-128 CBC-MAC over 4-tuple + ISN + timestamp (IPv4 & IPv6), 2-period expiry window, replay cache | [`verify_net_exploits.cpp`](../tests/net/verify_net_exploits.cpp) |
| **QUIC CID Overflow / Jumbo Stack Overflow / Tag Underflow & TLS 1.3 ClientHello Bounds** | [`quic_engine.hpp`](../include/slabflux/net/quic_engine.hpp), [`tls_13_handshake.hpp`](../include/slabflux/net/tls_13_handshake.hpp) | Enforces `dcid_len <= 20` and `scid_len <= 20` (RFC 9000 §17.2), `ptr + dcid_len < end` before `scid_len`, `len <= 1500` before stack `memcpy`, `payload_len >= pn_length + 16` before AEAD tag strip, and `ext_len` bounds on TLS 1.3 SNI/Supported Versions | [`verify_net_exploits.cpp`](../tests/net/verify_net_exploits.cpp) |
| **NACK Amplification & Seqlock Torn Reads** | [`nack_handler.hpp`](../include/slabflux/net/nack_handler.hpp), [`retransmission_buffer.hpp`](../include/slabflux/net/retransmission_buffer.hpp) | Clamped `LSN_distance << 8` shift, `now >= last_sent` squelch guard, explicit release/acquire `std::atomic_thread_fence` around Seqlock `BUSY_SENTINEL` | [`nack_handler.hpp`](../include/slabflux/net/nack_handler.hpp) |
| **Internet Checksum Overflow & Alignment** | [`tcp_wire_engine.hpp`](../include/slabflux/net/tcp_wire_engine.hpp) | 64 KiB periodic carry fold prevents 32-bit accumulator overflow on large buffers; odd-offset alignment handled cleanly | [`verify_net_exploits.cpp`](../tests/net/verify_net_exploits.cpp) |
| **HTTP/1.1 Smuggling, Overflow & Header Flood** | [`baremetal_parser.hpp`](../include/slabflux/transport/baremetal_parser.hpp) | Rejects duplicate `Content-Length`, `Content-Length` + `Transfer-Encoding`, invalid header-key CTL/whitespace, `MAX_HEADERS` / `MAX_METHOD_SIZE` / `MAX_BODY_SIZE` overflows, and bare `\r` | [`verify_net_exploits.cpp`](../tests/net/verify_net_exploits.cpp), [`net_stack_fuzz.cpp`](../tests/fuzz/net_stack_fuzz.cpp) |
| **HTTP/2 Header Overflow, CONTINUATION Flood & HPACK Int Overflow** (`CVE-2016-1581`, `CVE-2019-9513`) | [`http2_parser.hpp`](../include/slabflux/transport/http2_parser.hpp), [`hpack.hpp`](../include/slabflux/transport/hpack.hpp) | Bounds-checks `out_ev.header_count` against `std::size(out_ev.headers)`, caps `CONTINUATION` headers at `64 KiB` and `DATA` at `16 MiB`, prevents `uint64_t` HPACK integer shift/add wrap | [`verify_net_exploits.cpp`](../tests/net/verify_net_exploits.cpp), [`http2_parser_test.cpp`](../tests/io/http2_parser_test.cpp) |
| **AEAD Ciphertext / Tag Forgery & Truncation** | [`aes_gcm_hardware.hpp`](../include/slabflux/security/aes_gcm_hardware.hpp) | Exact Intel Algorithm 1 `GF(2^128)` GHASH reduction; rejects single-bit ciphertext/tag flips, wrong key/sequence, and truncated inputs `< 16 B` | [`verify_net_exploits.cpp`](../tests/net/verify_net_exploits.cpp), [`verify_hot_path.cpp`](../tests/core/verify_hot_path.cpp) |
| **HFT Codec Tampering & LOB/Risk Abuse** | [`fix_codec.hpp`](../include/slabflux/hft/fix_codec.hpp), [`itch_ouch_codec.hpp`](../include/slabflux/hft/itch_ouch_codec.hpp), [`mold_soup_codec.hpp`](../include/slabflux/hft/mold_soup_codec.hpp), [`limit_order_book.hpp`](../include/slabflux/hft/limit_order_book.hpp), [`pre_trade_risk.hpp`](../include/slabflux/hft/pre_trade_risk.hpp), [`drop_copy_ledger.hpp`](../include/slabflux/hft/drop_copy_ledger.hpp) | FIX tag-10 checksum verification, strict bounds checks on ITCH/OUCH/MoldUDP64/SoupBinTCP, duplicate-ID/overfill/churn guards on LOB, `__uint128_t` notional overflow check + kill switch, immutable FNV-1a audit records | [`verify_net_exploits.cpp`](../tests/net/verify_net_exploits.cpp), [`verify_hft_stack.cpp`](../tests/hft/verify_hft_stack.cpp) |

---

## 2. How to Run All Security & Fuzz Suites

### Exploit Regression Suite (with real DPDK in-memory `rte_mbuf` pool)
```bash
clang++ -std=c++20 -O1 -g -DSLABFLUX_TEST_DPDK_DEFRAG -fsanitize=address,undefined \
  -fno-omit-frame-pointer -Iinclude $(pkg-config --cflags libdpdk) -march=native \
  tests/net/verify_net_exploits.cpp -o /tmp/verify_net_exploits $(pkg-config --libs libdpdk)
/tmp/verify_net_exploits
```

### Coverage-Guided `libFuzzer` (HTTP/1.1, FIX, ITCH, MoldUDP64, SoupBinTCP)
```bash
clang++ -std=c++20 -O2 -g -march=native -fsanitize=fuzzer,address,undefined \
  -fno-omit-frame-pointer -Iinclude tests/fuzz/net_stack_fuzz.cpp -o /tmp/net_stack_fuzz
/tmp/net_stack_fuzz -max_total_time=10 -print_final_stats=1
```
