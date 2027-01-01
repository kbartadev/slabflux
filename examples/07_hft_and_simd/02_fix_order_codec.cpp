/**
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
