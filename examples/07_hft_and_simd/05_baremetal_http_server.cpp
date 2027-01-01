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
 * @file 05_baremetal_http_server.cpp
 * @brief Minimal zero-allocation HTTP/1.1 keep-alive server built on
 *        baremetal_parser with prebaked response templates and --selftest mode.
 */

#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <thread>

#include "slabflux/transport/baremetal_parser.hpp"

static constexpr std::string_view kPrebakedOk =
    "HTTP/1.1 200 OK\r\n"
    "Content-Type: text/plain\r\n"
    "Content-Length: 2\r\n"
    "Connection: keep-alive\r\n\r\n"
    "OK";

static constexpr std::string_view kPrebakedNotFound =
    "HTTP/1.1 404 Not Found\r\n"
    "Content-Length: 9\r\n"
    "Connection: keep-alive\r\n\r\n"
    "Not Found";

static void handle_client(int cfd) noexcept {
    int yes = 1;
    ::setsockopt(cfd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));

    alignas(64) char rx[4096];
    slabflux::transport::http_frame frame{};

    while (true) {
        ssize_t n = ::recv(cfd, rx, sizeof(rx), 0);
        if (n <= 0) break;

        frame.total_bytes_consumed = 0;
        frame.consumed_in_state = 0;
        frame.internal_state = slabflux::transport::parser_state::METHOD;

        auto st = slabflux::transport::baremetal_parser::parse(
            std::string_view(rx, static_cast<std::size_t>(n)), frame);
        if (st != slabflux::transport::parser_status::OK) break;

        const std::string_view resp = (frame.uri == "/health" || frame.uri == "/")
            ? kPrebakedOk
            : kPrebakedNotFound;
        if (::send(cfd, resp.data(), resp.size(), MSG_NOSIGNAL) <= 0) break;
    }
    ::close(cfd);
}

int main(int argc, char** argv) {
    const bool selftest = (argc >= 2 && std::strcmp(argv[1], "--selftest") == 0);
    uint16_t port = selftest ? 0 : 8080;

    int lfd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (lfd < 0) return 1;
    int yes = 1;
    ::setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(port);
    if (::bind(lfd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || ::listen(lfd, 128) != 0) {
        ::close(lfd);
        return 1;
    }
    socklen_t alen = sizeof(addr);
    ::getsockname(lfd, reinterpret_cast<sockaddr*>(&addr), &alen);
    port = ntohs(addr.sin_port);

    if (!selftest) {
        std::printf("SlabFlux HTTP/1.1 server listening on http://127.0.0.1:%u\n", port);
        while (true) {
            int cfd = ::accept(lfd, nullptr, nullptr);
            if (cfd >= 0) handle_client(cfd);
        }
    }

    // Self-test: send 10,000 keep-alive HTTP/1.1 requests over loopback
    std::thread server([lfd] {
        int cfd = ::accept(lfd, nullptr, nullptr);
        if (cfd >= 0) handle_client(cfd);
    });

    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    dst.sin_port = htons(port);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&dst), sizeof(dst)) != 0) {
        ::close(fd);
        server.join();
        ::close(lfd);
        return 1;
    }

    constexpr std::string_view req =
        "GET /health HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: keep-alive\r\n\r\n";
    constexpr int kReqs = 10000;
    char rx[512];
    int ok = 0;

    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < kReqs; ++i) {
        if (::send(fd, req.data(), req.size(), MSG_NOSIGNAL) <= 0) break;
        ssize_t r = ::recv(fd, rx, sizeof(rx), 0);
        if (r > 0 && std::string_view(rx, static_cast<std::size_t>(r)).find("200 OK") != std::string_view::npos) {
            ++ok;
        }
    }
    auto t1 = std::chrono::steady_clock::now();
    ::close(fd);
    server.join();
    ::close(lfd);

    const double secs = std::chrono::duration<double>(t1 - t0).count();
    const double rps = ok / secs;
    std::printf("HTTP/1.1 keep-alive selftest: %d/%d 200 OK (%.0f req/s, %.2f us avg RTT)\n",
                ok, kReqs, rps, (secs * 1e6) / ok);
    return (ok == kReqs) ? 0 : 1;
}
