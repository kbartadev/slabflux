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
 * @file 02_fix_order_codec.cpp
 * @brief Zero-allocation FIX 4.4 NewOrderSingle encode, decode, and checksum tamper rejection.
 */

#include <cstdint>
#include <cstdio>
#include <span>
#include <string_view>

#include "slabflux/hft/fix_codec.hpp"

using namespace slabflux::hft;

int main() {
    uint8_t wire[256]{};
    const std::size_t len = encode_fix_new_order_single(
        "BUYER1", "EXCH1", 42, "ORD42", "AAPL", '1', 250, 185000, wire);
    if (len == 0) return 1;

    fix_view parsed{};
    const bool ok = decode_fix(std::string_view(reinterpret_cast<const char*>(wire), len), parsed);
    if (!ok) return 1;

    std::printf("FIX decoded: type=%.*s clOrdId=%.*s sym=%.*s side=%c qty=%u price=%lld csum_ok=%u\n",
                static_cast<int>(parsed.msg_type.size()), parsed.msg_type.data(),
                static_cast<int>(parsed.cl_ord_id.size()), parsed.cl_ord_id.data(),
                static_cast<int>(parsed.symbol.size()), parsed.symbol.data(),
                parsed.side, parsed.order_qty,
                static_cast<long long>(parsed.price_ticks),
                parsed.checksum_ok);

    // Flip 1 bit and verify tag-10 checksum catches corruption
    wire[20] ^= 0x01;
    const bool rejected = !decode_fix(std::string_view(reinterpret_cast<const char*>(wire), len), parsed);
    std::printf("Tampered FIX message rejected: %s\n", rejected ? "YES" : "NO");
    return rejected ? 0 : 1;
}
