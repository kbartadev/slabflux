/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 */

#include <benchmark/benchmark.h>
#include <thread>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <linux/if_ether.h>
#include <linux/if_packet.h>
#include <unistd.h>
#include <immintrin.h>
#include <iostream>
#include <vector>

#if __has_include(<bpf/libbpf.h>)
#include <bpf/libbpf.h>
#endif
#if __has_include(<xdp/libxdp.h>)
#include <xdp/libxdp.h>
#endif

#include "slabflux/core/spsc_conduit.hpp"
#include "slabflux/core/pinned_allocator_spsc.hpp"
#include "slabflux/io/uring_ingress_xdp.hpp"
#include "slabflux/io/uring_egress_xdp.hpp"
#include "slabflux/io/uring_duplex_xdp.hpp"
#include "slabflux/core/mpmc_pool.hpp"
#include "slabflux/transport/wire_protocol.hpp"

using namespace slabflux;
using namespace slabflux::io;

struct real_xdp_logic {
    std::size_t frames_received{0};

    bool on_raw_frame(const void* frame, size_t /*len*/) noexcept {
        frames_received++;
        benchmark::DoNotOptimize(frame);
        return true;
    }

    void on_vector_batch(void** frames, size_t count) noexcept {
        frames_received += count;
        benchmark::DoNotOptimize(frames);
    }
};

static void silence_xdp_logs() noexcept {
    static bool silenced = []() {
#if __has_include(<bpf/libbpf.h>)
        ::libbpf_set_print(nullptr);
#endif
#if __has_include(<xdp/libxdp.h>)
        ::libxdp_set_print(nullptr);
#endif
        return true;
    }();
    (void)silenced;
}

static void init_dummy_eth_frame(void* buf, size_t len) noexcept {
    auto* bytes = static_cast<uint8_t*>(buf);
    std::memset(bytes, 0, len);
    if (len >= 14) {
        // Broadcast destination MAC
        std::memset(bytes, 0xFF, 6);
        // Locally administered source MAC
        bytes[6] = 0x02; bytes[7] = 0x00; bytes[8] = 0x00;
        bytes[9] = 0x00; bytes[10] = 0x00; bytes[11] = 0x01;
        // Local experimental EtherType 0x88B5
        bytes[12] = 0x88; bytes[13] = 0xB5;
    }
}

static void teardown_veth() {
    (void)std::system("ip link del veth_rx >/dev/null 2>&1");
}

static void setup_veth() {
    silence_xdp_logs();
    teardown_veth();
    // Create isolated veth pair for testing
    (void)std::system("ip link add veth_rx type veth peer name veth_tx >/dev/null 2>&1");
    (void)std::system("ip link set veth_rx up >/dev/null 2>&1");
    (void)std::system("ip link set veth_tx up >/dev/null 2>&1");

    // Promisc mode and disable hardware offloads for AF_XDP on veth
    (void)std::system("ip link set veth_rx promisc on >/dev/null 2>&1");
    (void)std::system("ip link set veth_tx promisc on >/dev/null 2>&1");
    (void)std::system("ethtool -K veth_rx rx off tx off >/dev/null 2>&1");
    (void)std::system("ethtool -K veth_tx rx off tx off >/dev/null 2>&1");
}

struct xsk_driver {
    ::xsk_socket* xsk{nullptr};
    ::xsk_umem* umem{nullptr};
    ::xsk_ring_prod fill{};
    ::xsk_ring_cons comp{};
    ::xsk_ring_cons rx{};
    ::xsk_ring_prod tx{};

    ~xsk_driver() {
        close();
    }

    void close() noexcept {
        if (xsk) {
            xdp_shim::socket_delete(xsk);
            xsk = nullptr;
        }
        if (umem) {
            xdp_shim::umem_delete(umem);
            umem = nullptr;
        }
    }

    bool bind(const char* ifname, void* buffer_area, size_t buffer_size) {
        xdp_shim::umem_params umem_p{2048, 2048, 4096, 0, 0};
        if (xdp_shim::umem_create(&umem, buffer_area, buffer_size, &fill, &comp, umem_p) < 0) return false;
        xdp_shim::socket_params sock_p{2048, 2048, 0, 0};
        if (xdp_shim::socket_create(&xsk, ifname, 0, umem, &rx, &tx, sock_p) < 0) {
            xdp_shim::umem_delete(umem);
            umem = nullptr;
            return false;
        }
        return true;
    }
};

static void BM_Real_AF_XDP_Ingress(benchmark::State& state) {
    if (geteuid() != 0) {
        state.SkipWithError("Real AF_XDP benchmark requires root (sudo) privileges.");
        return;
    }

    setup_veth();

    real_xdp_logic logic;
    using FrameType = transport::raw_tcp_frame;

    core::mpmc_pool<FrameType, 4096> pool;
    auto ingress = std::make_unique<uring_ingress_xdp<FrameType, 4096, real_xdp_logic, io_backend::af_xdp_bypass>>(logic);

    if (!ingress->bind_to_nic("veth_rx", 0, pool)) {
        ingress.reset();
        teardown_veth();
        state.SkipWithError("Failed to bind AF_XDP to veth_rx. Ensure libxdp/libbpf is loaded and kernel supports XDP.");
        return;
    }

    std::atomic<bool> running{true};
    std::atomic<bool> gen_ready{false};

    // Background thread: push raw L2 packets into veth_tx
    std::thread traffic_generator([&running, &gen_ready]() {
        int sock = socket(AF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
        if (sock < 0) {
            gen_ready.store(true, std::memory_order_release);
            return;
        }

        struct ifreq ifr{};
        std::strncpy(ifr.ifr_name, "veth_tx", IFNAMSIZ - 1);
        ioctl(sock, SIOCGIFINDEX, &ifr);

        struct sockaddr_ll saddr{};
        saddr.sll_family = AF_PACKET;
        saddr.sll_ifindex = ifr.ifr_ifindex;
        saddr.sll_halen = ETH_ALEN;
        std::memset(saddr.sll_addr, 0xFF, ETH_ALEN);

        char dummy_packet[64];
        init_dummy_eth_frame(dummy_packet, sizeof(dummy_packet));

        // Prime initial burst before signaling benchmark start
        for (int i = 0; i < 64; ++i) {
            sendto(sock, dummy_packet, sizeof(dummy_packet), 0, (struct sockaddr*)&saddr, sizeof(saddr));
        }
        gen_ready.store(true, std::memory_order_release);

        while (running.load(std::memory_order_relaxed)) {
            for (int i = 0; i < 32; ++i) {
                sendto(sock, dummy_packet, sizeof(dummy_packet), 0, (struct sockaddr*)&saddr, sizeof(saddr));
            }
            _mm_pause();
        }
        close(sock);
    });

    while (!gen_ready.load(std::memory_order_acquire)) {
        _mm_pause();
    }

    uint64_t actual_items = 0;

    for (auto _ : state) {
        logic.frames_received = 0;
        ingress->poll(pool);
        actual_items += logic.frames_received;
    }

    running.store(false, std::memory_order_release);
    traffic_generator.join();
    ingress.reset();
    teardown_veth();

    state.SetBytesProcessed(actual_items * 64);
    state.SetItemsProcessed(actual_items);
}
BENCHMARK(BM_Real_AF_XDP_Ingress)->Iterations(50000)->Unit(benchmark::kNanosecond)->UseRealTime();

static void BM_Real_AF_XDP_Egress(benchmark::State& state) {
    if (geteuid() != 0) {
        state.SkipWithError("Real AF_XDP benchmark requires root (sudo) privileges.");
        return;
    }
    setup_veth();

    using FrameType = transport::raw_tcp_frame;
    using Conduit = core::spsc_conduit<core::tagged_pointer, 4096>;
    using Pool = core::pinned_allocator_spsc<FrameType, 4096>;

    Conduit conduit;
    Pool pool;
    xsk_driver driver;

    if (!driver.bind("veth_rx", pool.get_raw_ptr(), pool.get_raw_ptr_size())) {
        driver.close();
        teardown_veth();
        state.SkipWithError("Failed to bind AF_XDP to veth_rx.");
        return;
    }

    std::atomic<bool> running{true};
    uring_egress_xdp<Conduit, Pool, 1024> egress(driver.xsk, driver.tx, driver.comp, conduit, pool, running);

    std::thread traffic_sink([&running]() {
        int sock = socket(AF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
        if (sock < 0) return;

        struct ifreq ifr{};
        std::strncpy(ifr.ifr_name, "veth_tx", IFNAMSIZ - 1);
        ioctl(sock, SIOCGIFINDEX, &ifr);

        struct sockaddr_ll saddr{};
        saddr.sll_family = AF_PACKET;
        saddr.sll_ifindex = ifr.ifr_ifindex;
        saddr.sll_protocol = htons(ETH_P_ALL);
        bind(sock, (struct sockaddr*)&saddr, sizeof(saddr));

        char dummy_packet[2048];
        while (running.load(std::memory_order_relaxed)) {
            while (recvfrom(sock, dummy_packet, sizeof(dummy_packet), MSG_DONTWAIT, nullptr, nullptr) > 0) {}
            _mm_pause();
        }
        close(sock);
    });

    uint64_t actual_items = 0;

    for (auto _ : state) {
        FrameType* alloc_batch[32];
        size_t n = pool.make_batch(alloc_batch, 32);
        if (n > 0) {
            core::tagged_pointer tokens[32];
            for (size_t i = 0; i < n; ++i) {
                init_dummy_eth_frame(alloc_batch[i]->data, 64);
                alloc_batch[i]->payload_length = 64;
                tokens[i] = core::tagged_pointer::pack(1, alloc_batch[i]);
            }
            size_t pushed = conduit.push_batch(tokens, n);
            if (pushed < n) pool.release_batch(alloc_batch + pushed, n - pushed);
            actual_items += pushed;
        }

        egress.poll_egress();
    }

    running.store(false, std::memory_order_release);
    traffic_sink.join();
    driver.close();
    teardown_veth();

    state.SetBytesProcessed(actual_items * 64);
    state.SetItemsProcessed(actual_items);
}
BENCHMARK(BM_Real_AF_XDP_Egress)->Iterations(50000)->Unit(benchmark::kNanosecond)->UseRealTime();

static void BM_Real_AF_XDP_Duplex(benchmark::State& state) {
    if (geteuid() != 0) {
        state.SkipWithError("Real AF_XDP benchmark requires root (sudo) privileges.");
        return;
    }
    setup_veth();

    using FrameType = transport::raw_tcp_frame;
    using Conduit = core::spsc_conduit<core::tagged_pointer, 4096>;
    using Pool = core::pinned_allocator_spsc<FrameType, 4096>;

    Conduit in_conduit, out_conduit;
    Pool pool;
    xsk_driver driver;

    if (!driver.bind("veth_rx", pool.get_raw_ptr(), pool.get_raw_ptr_size())) {
        driver.close();
        teardown_veth();
        state.SkipWithError("Failed to bind AF_XDP to veth_rx.");
        return;
    }

    // Partition UMEM cleanly into disjoint TX (lower half: pool indices 0..2047)
    // and RX (upper half: 4096-byte chunks starting past index 2048) regions so
    // AF_XDP Fill Ring writes never collide with active TX frames.
    std::vector<FrameType*> tx_keep;
    tx_keep.reserve(2048);
    {
        FrameType* tmp[32];
        while (size_t got = pool.make_batch(tmp, 32)) {
            for (size_t i = 0; i < got; ++i) {
                if (pool.get_index(tmp[i]) < 2048) {
                    tx_keep.push_back(tmp[i]);
                }
            }
        }
        for (FrameType* f : tx_keep) {
            init_dummy_eth_frame(f->data, 64);
            f->payload_length = 64;
            pool.release(f);
        }
    }

    const uint32_t rx_chunk_start = static_cast<uint32_t>(((2048 * sizeof(FrameType)) + 4095) / 4096);
    const uint32_t total_payload_chunks = static_cast<uint32_t>((4096 * sizeof(FrameType)) / 4096);
    for (uint32_t chunk = rx_chunk_start; chunk < total_payload_chunks; ++chunk) {
        uint32_t idx;
        if (xdp_shim::fill_reserve(&driver.fill, 1, &idx) == 1) {
            *xdp_shim::fill_addr(&driver.fill, idx) = static_cast<uint64_t>(chunk) * 4096;
            xdp_shim::fill_submit(&driver.fill, 1);
        }
    }

    std::atomic<bool> running{true};
    std::atomic<bool> echo_ready{false};
    uring_duplex_xdp<Conduit, Conduit, Pool, 1024> duplex(
        driver.xsk, driver.fill, driver.comp, driver.rx, driver.tx,
        in_conduit, out_conduit, pool, running
    );

    std::thread traffic_echo([&running, &echo_ready]() {
        int sock = socket(AF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
        if (sock < 0) {
            echo_ready.store(true, std::memory_order_release);
            return;
        }
        struct ifreq ifr{};
        std::strncpy(ifr.ifr_name, "veth_tx", IFNAMSIZ - 1);
        ioctl(sock, SIOCGIFINDEX, &ifr);
        struct sockaddr_ll saddr{};
        saddr.sll_family = AF_PACKET;
        saddr.sll_ifindex = ifr.ifr_ifindex;
        saddr.sll_protocol = htons(ETH_P_ALL);
        bind(sock, (struct sockaddr*)&saddr, sizeof(saddr));
        echo_ready.store(true, std::memory_order_release);

        char buffer[2048];
        while (running.load(std::memory_order_relaxed)) {
            struct sockaddr_ll from{};
            socklen_t from_len = sizeof(from);
            int len = recvfrom(sock, buffer, sizeof(buffer), MSG_DONTWAIT, (struct sockaddr*)&from, &from_len);
            if (len > 0) {
                if (from.sll_pkttype != PACKET_OUTGOING) {
                    sendto(sock, buffer, len, 0, (struct sockaddr*)&saddr, sizeof(saddr));
                }
            } else {
                _mm_pause();
            }
        }
        close(sock);
    });

    while (!echo_ready.load(std::memory_order_acquire)) {
        _mm_pause();
    }

    uint64_t actual_items = 0;
    for (auto _ : state) {
        FrameType* alloc_batch[32];
        size_t n = pool.make_batch(alloc_batch, 32);
        if (n > 0) {
            core::tagged_pointer tx_tokens[32];
            for (size_t i = 0; i < n; ++i) {
                alloc_batch[i]->payload_length = 64;
                tx_tokens[i] = core::tagged_pointer::pack(1, alloc_batch[i]);
            }
            size_t pushed = out_conduit.push_batch(tx_tokens, n);
            if (pushed < n) pool.release_batch(alloc_batch + pushed, n - pushed);
            actual_items += pushed;
        }

        duplex.poll_runtime();
        core::tagged_pointer rx_tokens[32];
        actual_items += in_conduit.pop_batch(rx_tokens, 32);
    }

    running.store(false, std::memory_order_release);
    traffic_echo.join();
    driver.close();
    teardown_veth();

    state.SetBytesProcessed(actual_items * 64);
    state.SetItemsProcessed(actual_items);
}
BENCHMARK(BM_Real_AF_XDP_Duplex)->Iterations(50000)->Unit(benchmark::kNanosecond)->UseRealTime();

BENCHMARK_MAIN();
