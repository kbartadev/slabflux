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
 * ============================================================================*/

#include <benchmark/benchmark.h>
#include <chrono>
#include <memory>
#include <cstring>
#include <atomic>
#include <string>
#include <string_view>
#ifndef _WIN32
#include <netinet/tcp.h>
#endif

#include "slabflux/core.hpp"
#include "slabflux/transport/http_frame.hpp"
#include "slabflux/transport/baremetal_parser.hpp"
#include "slabflux/net/network_conduit.hpp"
#include "slabflux/platform/os.hpp"

using namespace slabflux;

struct routed_http_event : transport::http_frame {
    static constexpr uint32_t TYPE_ID = 200;
};

struct compute_sink {
    uint64_t verified_count = 0;
    SLAB_FORCE_INLINE void on(routed_http_event& ev) noexcept {
        if (ev.uri.size() > 1 && ev.uri[1] == 'p') {
            verified_count++;
        }
    }
};

/**
 * @brief Kernel Conduit Factory.
 * Establishes a loopback interface for kernel-tax measurement.
 */
struct kernel_conduit_factory {
    static void create_loopback_pair(slabflux::os::socket_t& tx, slabflux::os::socket_t& rx) {
        using namespace slabflux::os;
        
        socket_t listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = ::htonl(INADDR_LOOPBACK);
        
        bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
        listen(listener, 1);

        socklen_t len = sizeof(addr);
        getsockname(listener, reinterpret_cast<sockaddr*>(&addr), &len);

        tx = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        connect(tx, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
        rx = accept(listener, nullptr, nullptr);

#ifdef _WIN32
        set_nonblocking(tx);
        set_nonblocking(rx);
#else
        // Keep sockets blocking for io_uring so IORING_OP_RECV + MSG_WAITALL
        // arms async kernel poll instead of immediately failing with -EAGAIN.
        int one = 1;
        setsockopt(tx, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
        setsockopt(rx, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
#endif
        close_socket(listener);
    }
};

static void BM_NetworkConduit_KernelTax(benchmark::State& state) {
    auto tx_domain = std::make_unique<runtime_domain<routed_http_event>>();
    auto rx_domain = std::make_unique<runtime_domain<routed_http_event>>();
    auto& tx_pool = tx_domain->get_pool<routed_http_event>();
    compute_sink core_logic;

    slabflux::os::socket_t tx_fd, rx_fd;
    kernel_conduit_factory::create_loopback_pair(tx_fd, rx_fd);

    auto tx_bridge = std::make_unique<slabflux::net::network_conduit<routed_http_event, 4096>>();
    auto rx_bridge = std::make_unique<slabflux::net::network_conduit<routed_http_event, 4096>>();
    tx_bridge->bind_socket(tx_fd);
    rx_bridge->bind_socket(rx_fd);

    // Pre-arm RX ring before entering the timed loop
    rx_bridge->poll_rx(*rx_domain, core_logic);

    const char* raw_req = "GET /price HTTP/1.1\r\nHost: slabflux.hft\r\n\r\n";
    std::string_view req_view(raw_req);

    for (auto _ : state) {
        auto ev = tx_pool.make();
        while (SL_EXPECT_FALSE(!ev)) {
            tx_bridge->poll_tx(*tx_domain);
            ev = tx_pool.make();
            _mm_pause();
        }
        ev->reset();
        if (transport::baremetal_parser::parse(req_view, *ev) == transport::parser_status::OK) {
#ifndef _WIN32
            // Release RAII ownership to network_conduit_uring (drain_tx_cqes releases back to tx_domain)
            routed_http_event* raw_ev = ev.release();
            while (SL_EXPECT_FALSE(!tx_bridge->push(raw_ev))) {
                tx_bridge->poll_tx(*tx_domain);
                _mm_pause();
            }
#else
            while (SL_EXPECT_FALSE(!tx_bridge->push(ev))) {
                tx_bridge->poll_tx(*tx_domain);
                _mm_pause();
            }
#endif
        }

        // 1. Kick the Kernel / reap TX completions
        tx_bridge->poll_tx(*tx_domain);

        // 2. Poll for Kernel Delivery (real wall-clock deadline instead of short spin count)
        uint64_t start_count = core_logic.verified_count;
        bool success = false;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);

        while (true) {
            rx_bridge->poll_rx(*rx_domain, core_logic);
            tx_bridge->poll_tx(*tx_domain);
            if (core_logic.verified_count > start_count) {
                success = true;
                break;
            }
            if (std::chrono::steady_clock::now() >= deadline) {
                break;
            }
            _mm_pause();
        }

        if (!success) {
            std::string msg = "Kernel Timeout: Socket failed to deliver data (tx_alive="
                + std::to_string(tx_bridge->is_alive())
                + ", rx_alive=" + std::to_string(rx_bridge->is_alive())
#ifndef _WIN32
                + ", tx_sub=" + std::to_string(tx_bridge->tx_submitted())
                + ", tx_done=" + std::to_string(tx_bridge->tx_completed())
                + ", tx_res=" + std::to_string(tx_bridge->last_tx_res())
                + ", rx_sub=" + std::to_string(rx_bridge->rx_submitted())
                + ", rx_done=" + std::to_string(rx_bridge->rx_completed())
                + ", rx_inf=" + std::to_string(rx_bridge->rx_inflight())
                + ", rx_res=" + std::to_string(rx_bridge->last_rx_res())
                + ", fixed=" + std::to_string(tx_bridge->fixed_file_registered()) + "/" + std::to_string(rx_bridge->fixed_file_registered())
#endif
                + ", verified=" + std::to_string(core_logic.verified_count) + ")";
            state.SkipWithError(msg.c_str());
            break;
        }
    }

    state.SetItemsProcessed(core_logic.verified_count);

    // Bridges close their bound sockets on destruction on Linux; destroy before domains.
    tx_bridge.reset();
    rx_bridge.reset();
#ifdef _WIN32
    slabflux::os::close_socket(tx_fd);
    slabflux::os::close_socket(rx_fd);
#endif
}

BENCHMARK(BM_NetworkConduit_KernelTax)->Unit(benchmark::kNanosecond);
BENCHMARK_MAIN();
