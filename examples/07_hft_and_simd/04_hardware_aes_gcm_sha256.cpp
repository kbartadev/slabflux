/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 *
 * ============================================================================
 * SLABFLUX SOFTWARE ENGINE
 * Copyright (c) 2026 Kristóf Barta (https://github.com/kbartadev)
 * ============================================================================
 * SOURCE-AVAILABLE CODEBASE
 *
 * This source file is distributed under the conditions of the SLABFLUX 
 * SOURCE-AVAILABLE AND ECOSYSTEM LICENSE (the "License").
 *
 * ----------------------------------------------------------------------------
 * CRITICAL WARNING
 * ----------------------------------------------------------------------------
 * This module may execute outside standard OS mediation layers. Incorrect 
 * integration, misconfiguration, or unsafe deployment can result in:
 *
 *   • irreversible data corruption
 *   • kernel instability or panics
 *   • NIC or PCIe bus desynchronization
 *   • undefined hardware state transitions
 *   • permanent loss of system integrity
 *
 * Use only in controlled environments with full understanding of the 
 * architectural constraints and hardware implications.
 *
 * ----------------------------------------------------------------------------
 * USAGE GUIDELINES
 * ----------------------------------------------------------------------------
 * Execution, integration, and deployment by developers is permitted strictly 
 * subject to the conditional grants and structural limitations defined within 
 * the License. Please refer to the License for full terms regarding corporate 
 * deployment and replication.
 *
 * ----------------------------------------------------------------------------
 * LIMITATION OF LIABILITY
 * ----------------------------------------------------------------------------
 * TO THE MAXIMUM EXTENT PERMITTED BY LAW, IN NO EVENT SHALL THE AUTHOR OR 
 * COPYRIGHT HOLDER BE LIABLE FOR ANY CLAIM, DAMAGES, OR OTHER LIABILITY, 
 * WHETHER IN AN ACTION OF CONTRACT, TORT, OR OTHERWISE, ARISING FROM, OUT OF, 
 * OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 * ----------------------------------------------------------------------------
 * DISCLAIMER OF WARRANTY
 * ----------------------------------------------------------------------------
 * THIS SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR 
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, 
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 *
 * See accompanying LICENSE and NOTICE files for the integrated terms of use.
 * ============================================================================*
 * @file 04_hardware_aes_gcm_sha256.cpp
 * @brief Hardware SHA-NI SHA-256 (NIST "abc" KAT) and VAES/VPCLMULQDQ AES-128-GCM round-trip.
 */

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "slabflux/security/aes_gcm_hardware.hpp"
#include "slabflux/security/sha256_hardware.hpp"

int main() {
    // 1. SHA-256 NIST KAT vector for "abc"
    uint32_t state[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };
    uint8_t msg[64]{'a', 'b', 'c'};
    slabflux::security::sha256_hardware::finalize(state, msg, 3, 3);
    const auto* digest = reinterpret_cast<const uint8_t*>(state);
    const bool sha_ok = (digest[0] == 0xba && digest[1] == 0x78 && digest[2] == 0x16 && digest[3] == 0xbf);
    std::printf("SHA-256(\"abc\") prefix=%02x%02x%02x%02x ok=%s\n",
                digest[0], digest[1], digest[2], digest[3], sha_ok ? "YES" : "NO");

    // 2. AES-128-GCM hardware encrypt + decrypt round-trip with cached H^1..H^32
    const uint8_t key[16] = {
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
        0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f
    };
    const uint8_t iv[12] = {0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xab};
    const char original[] = "SLABFLUX_HARDWARE_AES_128_GCM_ROUNDTRIP_VERIFICATION_PAYLOAD_64B";
    constexpr std::size_t pt_len = 64;
    alignas(16) char buf[pt_len + 16]{}; // plaintext + 16-byte GCM tag appended in place
    std::memcpy(buf, original, pt_len);

    slabflux::security::aes_gcm_hardware::key_table kt{};
    slabflux::security::aes_gcm_hardware::init_key_table(key, kt);
    slabflux::security::aes_gcm_hardware::encrypt_in_place(kt, iv, 1ULL, buf, pt_len);
    const std::size_t out_len = slabflux::security::aes_gcm_hardware::decrypt_in_place(kt, iv, 1ULL, buf, pt_len + 16);
    const bool gcm_ok = (out_len == pt_len) && (std::memcmp(buf, original, pt_len) == 0);
    std::printf("AES-128-GCM round-trip ok=%s (out_len=%zu)\n", gcm_ok ? "YES" : "NO", out_len);

    return (sha_ok && gcm_ok) ? 0 : 1;
}
