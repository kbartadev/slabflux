# Tutorial 3.5: Chasing 18.77 GiB/s — AES-128-GCM with AVX-512 VAES & VPCLMULQDQ

**Goal:** Understand how [`include/slabflux/security/aes_gcm_hardware.hpp`](../../include/slabflux/security/aes_gcm_hardware.hpp) went from **1.33 GiB/s** to **18.77 GiB/s (~20.16 GB/s)** single-core on an AMD Ryzen 5 9600X (Zen 5) — a **14.1× speedup** with zero OpenSSL dependency, zero heap allocation, and verified RFC 8446 tag authentication.

---

## The Scoreboard (Real Measured Runs, 16 KiB Payload)

| Stage | Implementation | Encrypt Time | Throughput | Round-Trip Time | Speedup |
| :--- | :--- | ---: | ---: | ---: | ---: |
| 0 | 1-block scalar AES-NI + CLMUL | 11,464 ns | 1.33 GiB/s | 22,526 ns | 1.0× |
| 1 | 8-way SSE AES-NI + aggregated GHASH | 2,055 ns | 7.42 GiB/s | 4,194 ns | 5.6× |
| 2 | 8-way AVX-512 VAES + VPCLMULQDQ | 1,761 ns | 8.67 GiB/s | 3,192 ns | 6.5× |
| 3 | Fused pure-ZMM 128B loop (2 ZMM) | 1,250 ns | 12.21 GiB/s | 2,472 ns | 9.2× |
| 4 | Stitched 256B loop (4 ZMM, `H¹..H¹⁶`) | **813 ns** | **18.77 GiB/s** | **1,577 ns** | **14.1×** |

---

## Why Stage 0 Was Slow (1.33 GiB/s)

AES-128 has **10 rounds** with a serial dependency chain from round $r$ to round $r+1$. Encrypting **one 16-byte block at a time** leaves the CPU's execution units idle while waiting on:
1. `_mm_aesenc_si128` latency (repeated 10× per block).
2. A serial `ghash_mul` + Galois reduction on every single 16-byte block.
3. Temporary stack staging (`__builtin_memcpy` into an `alignas(16)` buffer) even on full blocks.

---

## The Four Optimizations That Unlocked 14.1×

### 1. Interleave 8 Independent Counter Blocks
In CTR mode, every block $i$ encrypts an independent counter `nonce + i`. Running 8 blocks in parallel hides the 10-round AES latency completely — **5.6× faster immediately**.

### 2. Aggregated GHASH (Horner-8 / Horner-16)
Because $GF(2^{128})$ multiplication is linear over XOR, 8 consecutive byte-swapped ciphertext blocks $C_0 \dots C_7$ satisfy:

$$S' = (S \oplus C_0)H^8 \oplus C_1 H^7 \oplus \dots \oplus C_7 H$$

You accumulate the unreduced 256-bit Karatsuba products (`lo`, `mid`, `hi`) across all 8 (or 16) blocks and call `ghash_reduce()` **once per 128 (or 256) bytes** instead of once per 16 bytes.

### 3. Fuse Everything Inside Pure ZMM Registers
Instead of writing keystream blocks to a stack array and repacking `__m128i` into `__m512i` on every iteration, hoist:
- `rk512[0..10]` (broadcast round keys)
- `bswap512` (GHASH byte-swap mask)
- `v_h0..v_h3` (precomputed powers $H^1 \dots H^{16}$)

outside the `while` loop so loads, AES rounds, XOR, byte-swap, and `vpclmulqdq` stay strictly in 512-bit ZMM registers.

### 4. Fix Alignment UB with `__builtin_memcpy`
Constructing the TLS 1.3 per-record nonce requires XORing an 8-byte sequence number at `nonce + 4` (4-byte aligned, **not** 8-byte aligned). Never use `reinterpret_cast<uint64_t*>(nonce + 4)` — UBSan flags it immediately. Use `__builtin_memcpy` to load, XOR, and store cleanly with zero overhead.

---

## Run It Yourself (Benchmark + Correctness + Sanitizers)

```cpp
#include <cassert>
#include <cstring>
#include <vector>
#include "slabflux/security/aes_gcm_hardware.hpp"

int main() {
    using slabflux::security::aes_gcm_hardware;
    alignas(16) const uint8_t key[16] = {
        0x2b,0x7e,0x15,0x16,0x28,0xae,0xd2,0xa6,
        0xab,0xf7,0x15,0x88,0x09,0xcf,0x4f,0x3c
    };
    alignas(16) __m128i rk[11];
    aes_gcm_hardware::expand_key(key, rk);
    const uint8_t iv[12] = {0,1,2,3,4,5,6,7,8,9,10,11};

    std::vector<char> buf(1024 + 16, 'A');
    aes_gcm_hardware::encrypt_in_place(rk, iv, 1, buf.data(), 1024);
    assert(aes_gcm_hardware::decrypt_in_place(rk, iv, 1, buf.data(), 1024 + 16) == 1024);

    // Tamper with a single tag bit: decrypt MUST return 0
    buf[1024 + 7] ^= 0x01;
    assert(aes_gcm_hardware::decrypt_in_place(rk, iv, 1, buf.data(), 1024 + 16) == 0);
    return 0;
}
```

Compile and run with ASan + UBSan:

```bash
g++ -std=c++20 -O2 -g -march=native -fsanitize=address,undefined \
    -Iinclude demo_gcm.cpp -o demo_gcm && ./demo_gcm
```

Then run the full benchmark:

```bash
# Against Google Benchmark v1.8.3:
./bm_security_crypto_bench
```

---

## Key Takeaways
- **Measure first, verify always:** Every optimization step passed `tests/core/verify_hot_path.cpp` (18 boundary lengths `0..16384B` + forged-tag and ciphertext bit-flip rejection) under both **SSE fallback** and **native AVX-512** ASan+UBSan builds.
- **Latency hiding beats clever scalar tricks:** Going from 1-block to 4-ZMM stitched 16-block processing turned a 1.33 GiB/s routine into **18.77 GiB/s** — matching or beating OpenSSL's single-core Zen 5 band with zero external dependencies.
