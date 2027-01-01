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
 * @file 01_hft_itch_lob_ouch_pipeline.cpp
 * @brief End-to-end zero-allocation HFT venue pipeline:
 *        MoldUDP64 -> ITCH 5.0 -> limit_order_book -> pre_trade_risk -> OUCH 4.2 -> drop_copy_ledger
 */

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>

#include "slabflux/hft/drop_copy_ledger.hpp"
#include "slabflux/hft/itch_ouch_codec.hpp"
#include "slabflux/hft/limit_order_book.hpp"
#include "slabflux/hft/mold_soup_codec.hpp"
#include "slabflux/hft/pre_trade_risk.hpp"

using namespace slabflux::hft;

static void write_be32(uint8_t* p, uint32_t v) noexcept {
    p[0] = static_cast<uint8_t>(v >> 24);
    p[1] = static_cast<uint8_t>(v >> 16);
    p[2] = static_cast<uint8_t>(v >> 8);
    p[3] = static_cast<uint8_t>(v);
}

static void write_be64(uint8_t* p, uint64_t v) noexcept {
    for (int i = 0; i < 8; ++i) p[i] = static_cast<uint8_t>(v >> (56 - i * 8));
}

int main() {
    limit_order_book<1024, 128> lob;
    drop_copy_ledger<256> ledger;
    risk_limits lim{};
    lim.max_order_qty = 1000;
    lim.min_price = 10000;
    lim.max_price = 500000;
    lim.max_notional = 50000000ULL;
    lim.max_abs_position = 5000;
    pre_trade_risk risk(lim);

    // Build a synthetic MoldUDP64 packet wrapping one ITCH 5.0 Add Order ('A')
    uint8_t mold_pkt[20 + 2 + 36]{};
    std::memcpy(mold_pkt, "SES0000001", 10);
    write_be64(mold_pkt + 10, 1ULL);
    mold_pkt[19] = 1; // 1 message
    mold_pkt[21] = 36;
    uint8_t* itch_msg = mold_pkt + 22;
    itch_msg[0] = 'A';
    write_be64(itch_msg + 11, 1001ULL);
    itch_msg[19] = 'B';
    write_be32(itch_msg + 20, 200u);
    std::memcpy(itch_msg + 24, "AAPL    ", 8);
    write_be32(itch_msg + 32, 185000u);

    uint8_t ouch_buf[49]{};
    uint16_t processed = for_each_moldudp64_message(mold_pkt, [&](std::span<const uint8_t> msg, uint64_t seq) {
        itch_event ev{};
        if (!decode_itch(msg, ev)) return;
        if (!lob.add_order(ev.order_ref, ev.side, ev.price, ev.shares)) return;

        auto decision = risk.check_order(ev.side, ev.price, ev.shares);
        uint64_t audit_seq = ledger.record(seq * 1000ULL, ev.order_ref, ev.stock, ev.side, ev.price, ev.shares, decision);
        if (decision == risk_reject_reason::ACCEPTED) {
            ouch_enter_order ord{};
            std::memcpy(ord.token, "ORD00000000001", 14);
            ord.side = ev.side;
            ord.shares = ev.shares;
            std::memcpy(ord.stock, ev.stock, 8);
            ord.price = ev.price;
            std::size_t bytes = encode_ouch_enter(ord, ouch_buf);
            auto b = lob.bbo();
            std::printf("ITCH seq=%llu -> LOB bid=%lldx%u -> risk=ACCEPTED -> OUCH=%zuB -> audit=#%llu (verified=%d)\n",
                        static_cast<unsigned long long>(seq),
                        static_cast<long long>(b.best_bid_price),
                        b.best_bid_qty,
                        bytes,
                        static_cast<unsigned long long>(audit_seq),
                        ledger.verify_record(audit_seq) ? 1 : 0);
        }
    });

    return processed == 1 ? 0 : 1;
}
