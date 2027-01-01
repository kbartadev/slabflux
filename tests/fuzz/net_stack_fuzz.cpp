/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 * @file net_stack_fuzz.cpp
 * @brief Coverage-guided libFuzzer target for HTTP/1.1, FIX 4.4, ITCH 5.0,
 *        MoldUDP64, and SoupBinTCP decoders under ASan + UBSan.
 */

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "slabflux/hft/fix_codec.hpp"
#include "slabflux/hft/itch_ouch_codec.hpp"
#include "slabflux/hft/mold_soup_codec.hpp"
#include "slabflux/transport/baremetal_parser.hpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, std::size_t size) {
    const std::span<const uint8_t> sp(data, size);
    const std::string_view sv(reinterpret_cast<const char*>(data), size);

    // 1. HTTP/1.1 parser
    slabflux::transport::http_frame frame{};
    (void)slabflux::transport::baremetal_parser::parse(sv, frame);

    // 2. FIX 4.4 decoder
    slabflux::hft::fix_view fv{};
    (void)slabflux::hft::decode_fix(sv, fv);

    // 3. ITCH 5.0 decoder
    slabflux::hft::itch_event iv{};
    (void)slabflux::hft::decode_itch(sp, iv);

    // 4. MoldUDP64 + nested ITCH
    (void)slabflux::hft::for_each_moldudp64_message(sp, [](std::span<const uint8_t> msg, uint64_t) {
        slabflux::hft::itch_event inner{};
        (void)slabflux::hft::decode_itch(msg, inner);
    });

    // 5. SoupBinTCP
    slabflux::hft::soup_packet soup{};
    (void)slabflux::hft::decode_soupbintcp(sp, soup);

    return 0;
}
