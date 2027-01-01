#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "slabflux/hft/itch_ouch_codec.hpp"
#include "slabflux/hft/limit_order_book.hpp"
#include "slabflux/hft/pre_trade_risk.hpp"

using namespace slabflux::hft;

static std::atomic<bool> g_trap{false};
static std::atomic<uint64_t> g_allocs{0};

void* operator new(std::size_t n) {
    if (g_trap.load(std::memory_order_relaxed)) g_allocs.fetch_add(1, std::memory_order_relaxed);
    void* p = std::malloc(n ? n : 1);
    if (!p) throw std::bad_alloc();
    return p;
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

static void write_be32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v >> 24);
    p[1] = static_cast<uint8_t>(v >> 16);
    p[2] = static_cast<uint8_t>(v >> 8);
    p[3] = static_cast<uint8_t>(v);
}
static void write_be64(uint8_t* p, uint64_t v) {
    for (int i = 0; i < 8; ++i) p[i] = static_cast<uint8_t>(v >> (56 - i * 8));
}

int main() {
    limit_order_book<1024, 128> lob;
    risk_limits lim{};
    lim.max_order_qty = 1000;
    lim.min_price = 1000;
    lim.max_price = 500000;
    lim.max_notional = 50000000ULL;
    lim.max_abs_position = 2000;
    pre_trade_risk risk(lim);

    g_allocs.store(0, std::memory_order_relaxed);
    g_trap.store(true, std::memory_order_release);

    // 1. ITCH Add Order ('A') -> decode -> LOB
    uint8_t add_bid[36]{};
    add_bid[0] = 'A';
    write_be64(add_bid + 11, 1001ULL);
    add_bid[19] = 'B';
    write_be32(add_bid + 20, 500u);
    std::memcpy(add_bid + 24, "AAPL    ", 8);
    write_be32(add_bid + 32, 185000u);

    itch_event ev{};
    assert(decode_itch(add_bid, ev));
    assert(ev.type == itch_msg_type::ADD_ORDER);
    assert(ev.order_ref == 1001ULL && ev.side == side_t::BUY && ev.shares == 500u && ev.price == 185000u);
    assert(lob.add_order(ev.order_ref, ev.side, ev.price, ev.shares));
    assert(!lob.add_order(1001ULL, side_t::BUY, 185000, 100)); // duplicate ID rejected

    // Add sell side
    assert(lob.add_order(2001ULL, side_t::SELL, 185100, 300));
    assert(lob.add_order(2002ULL, side_t::SELL, 185200, 400));
    auto b = lob.bbo();
    assert(b.has_bid && b.best_bid_price == 185000 && b.best_bid_qty == 500);
    assert(b.has_ask && b.best_ask_price == 185100 && b.best_ask_qty == 300);
    assert(!lob.is_crossed());

    // 2. Partial execute & delete updating top-of-book
    uint8_t exec_msg[31]{};
    exec_msg[0] = 'E';
    write_be64(exec_msg + 11, 2001ULL);
    write_be32(exec_msg + 19, 100u);
    assert(decode_itch(exec_msg, ev) && ev.type == itch_msg_type::ORDER_EXECUTED);
    assert(lob.execute_order(ev.order_ref, ev.shares));
    assert(lob.bbo().best_ask_qty == 200);

    uint8_t del_msg[19]{};
    del_msg[0] = 'D';
    write_be64(del_msg + 11, 2001ULL);
    assert(decode_itch(del_msg, ev) && ev.type == itch_msg_type::ORDER_DELETE);
    assert(lob.delete_order(ev.order_ref));
    assert(lob.bbo().best_ask_price == 185200 && lob.bbo().best_ask_qty == 400);

    // 3. Truncated / invalid ITCH frames safely rejected
    assert(!decode_itch(std::span<const uint8_t>(add_bid, 10), ev));
    assert(!decode_itch(std::span<const uint8_t>(), ev));
    uint8_t bad_side[36]{};
    bad_side[0] = 'A';
    bad_side[19] = 'Z';
    assert(!decode_itch(bad_side, ev));

    // 4. Pre-trade risk checks (accepted, qty, collar, notional, position, kill switch)
    assert(risk.check_order(side_t::BUY, 185000, 100) == risk_reject_reason::ACCEPTED);
    assert(risk.check_order(side_t::BUY, 185000, 1001) == risk_reject_reason::MAX_QTY_EXCEEDED);
    assert(risk.check_order(side_t::BUY, 999, 10) == risk_reject_reason::PRICE_COLLAR);
    assert(risk.check_order(side_t::BUY, 400000, 200) == risk_reject_reason::MAX_NOTIONAL);
    risk.on_fill(side_t::BUY, 1900);
    assert(risk.check_order(side_t::BUY, 10000, 200) == risk_reject_reason::MAX_POSITION);
    risk.trigger_kill_switch();
    assert(risk.check_order(side_t::SELL, 185000, 10) == risk_reject_reason::KILL_SWITCH_ACTIVE);
    risk.reset_kill_switch();
    assert(risk.check_order(side_t::SELL, 185000, 10) == risk_reject_reason::ACCEPTED);

    // 5. OUCH 4.2 Enter Order ('O') & Cancel Order ('X') encode
    ouch_enter_order ord{};
    std::memcpy(ord.token, "ORD00000000001", 14);
    ord.side = side_t::BUY;
    ord.shares = 100;
    std::memcpy(ord.stock, "AAPL    ", 8);
    ord.price = 185000;
    ord.tif = 0;

    uint8_t ouch_buf[49]{};
    assert(encode_ouch_enter(ord, ouch_buf) == 49);
    assert(ouch_buf[0] == 'O' && ouch_buf[15] == 'B');
    assert(encode_ouch_enter(ord, std::span<uint8_t>(ouch_buf, 10)) == 0);

    uint8_t cancel_buf[19]{};
    assert(encode_ouch_cancel(ord.token, 0, cancel_buf) == 19);
    assert(cancel_buf[0] == 'X');

    g_trap.store(false, std::memory_order_release);
    assert(g_allocs.load(std::memory_order_relaxed) == 0);

    std::printf("[PASS] ITCH 5.0 decode -> LOB -> pre_trade_risk -> OUCH 4.2 encode (0 heap allocs)\n");
    return 0;
}
