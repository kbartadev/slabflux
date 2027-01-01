#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

#include "slabflux/core/spsc_ring_conduit.hpp"
#include "slabflux/hft/drop_copy_ledger.hpp"
#include "slabflux/hft/itch_ouch_codec.hpp"
#include "slabflux/hft/limit_order_book.hpp"
#include "slabflux/hft/mold_soup_codec.hpp"
#include "slabflux/hft/pre_trade_risk.hpp"

using namespace slabflux::hft;

static std::atomic<bool> g_armed{false};
static std::atomic<uint64_t> g_allocs{0};

void* operator new(std::size_t n) {
    if (g_armed.load(std::memory_order_relaxed)) g_allocs.fetch_add(1, std::memory_order_relaxed);
    void* p = std::malloc(n ? n : 1);
    if (!p) throw std::bad_alloc();
    return p;
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

static inline uint64_t now_ns() noexcept {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
}
static inline void wr_be32(uint8_t* p, uint32_t v) noexcept {
    p[0] = static_cast<uint8_t>(v >> 24);
    p[1] = static_cast<uint8_t>(v >> 16);
    p[2] = static_cast<uint8_t>(v >> 8);
    p[3] = static_cast<uint8_t>(v);
}
static inline void wr_be64(uint8_t* p, uint64_t v) noexcept {
    for (int i = 0; i < 8; ++i) p[i] = static_cast<uint8_t>(v >> (56 - i * 8));
}

int main(int argc, char** argv) {
    uint64_t cycles = 1'000'000;
    if (argc >= 2) cycles = static_cast<uint64_t>(std::strtoull(argv[1], nullptr, 10));

    auto lob = std::make_unique<limit_order_book<4096, 256>>();
    auto ledger = std::make_unique<drop_copy_ledger<4096>>();
    auto egress = std::make_unique<slabflux::core::spsc_ring_conduit<uint64_t, 1024>>();

    risk_limits lim{};
    lim.max_order_qty = 1000;
    lim.min_price = 1000;
    lim.max_price = 500000;
    lim.max_notional = 500000000ULL;
    lim.max_abs_position = 1000000;
    pre_trade_risk risk(lim);

    const std::size_t sample_cap = std::min<uint64_t>(cycles, 200'000);
    std::vector<uint64_t> lats(sample_cap, 0);

    uint8_t mold_pkt[20 + 2 + 36]{};
    std::memcpy(mold_pkt, "SOAK000001", 10);
    mold_pkt[18] = 0; mold_pkt[19] = 1;
    mold_pkt[20] = 0; mold_pkt[21] = 36;
    uint8_t* add = mold_pkt + 22;
    add[0] = 'A';
    add[19] = 'B';
    wr_be32(add + 20, 100u);
    std::memcpy(add + 24, "AAPL    ", 8);

    uint8_t ouch_buf[49]{};
    ouch_enter_order ord{};
    std::memcpy(ord.token, "SOAKORD0000001", 14);
    std::memcpy(ord.stock, "AAPL    ", 8);

    g_allocs.store(0, std::memory_order_relaxed);
    g_armed.store(true, std::memory_order_release);

    uint64_t errors = 0;
    for (uint64_t i = 1; i <= cycles; ++i) {
        const uint64_t oid = i;
        const uint32_t px = 180000u + static_cast<uint32_t>(i & 127u);
        wr_be64(mold_pkt + 10, i);
        wr_be64(add + 11, oid);
        wr_be32(add + 32, px);

        const uint64_t t0 = now_ns();
        uint16_t n = for_each_moldudp64_message(mold_pkt, [&](std::span<const uint8_t> m, uint64_t) {
            itch_event ev{};
            if (!decode_itch(m, ev)) { ++errors; return; }
            if (!lob->add_order(ev.order_ref, ev.side, ev.price, ev.shares)) { ++errors; return; }
            auto rr = risk.check_order(ev.side, ev.price, ev.shares);
            if (rr != risk_reject_reason::ACCEPTED) { ++errors; return; }
            ord.side = ev.side; ord.shares = ev.shares; ord.price = ev.price;
            if (encode_ouch_enter(ord, ouch_buf) != 49) { ++errors; return; }
            const uint64_t aseq = ledger->record(t0, ev.order_ref, ev.stock, ev.side, ev.price, ev.shares, rr);
            if (!ledger->verify_record(aseq)) { ++errors; return; }
            if (!egress->try_push(aseq)) { ++errors; return; }
            uint64_t popped = 0;
            if (!egress->try_pop(popped) || popped != aseq) { ++errors; return; }
            if (!lob->delete_order(ev.order_ref)) { ++errors; return; }
        });
        const uint64_t t1 = now_ns();
        if (n != 1) ++errors;
        if (i <= sample_cap) lats[i - 1] = t1 - t0;
    }

    g_armed.store(false, std::memory_order_release);
    const uint64_t allocs = g_allocs.load(std::memory_order_relaxed);
    std::sort(lats.begin(), lats.end());
    auto at = [&](double p) -> uint64_t {
        return lats[static_cast<std::size_t>(p * static_cast<double>(lats.size() - 1))];
    };
    std::printf("HFT_SOAK cycles=%llu allocs=%llu errors=%llu p50=%llu p99=%llu p99.9=%llu p99.99=%llu max_ns=%llu\n",
                static_cast<unsigned long long>(cycles),
                static_cast<unsigned long long>(allocs),
                static_cast<unsigned long long>(errors),
                static_cast<unsigned long long>(at(0.50)),
                static_cast<unsigned long long>(at(0.99)),
                static_cast<unsigned long long>(at(0.999)),
                static_cast<unsigned long long>(at(0.9999)),
                static_cast<unsigned long long>(lats.back()));
    return (allocs == 0 && errors == 0) ? 0 : 1;
}
