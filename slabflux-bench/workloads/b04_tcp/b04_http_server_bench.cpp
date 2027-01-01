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
#include <fstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "slabflux/transport/baremetal_parser.hpp"

namespace {

constexpr std::string_view kReq =
    "GET /health HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: keep-alive\r\n\r\n";

constexpr std::string_view kOkResp =
    "HTTP/1.1 200 OK\r\n"
    "Content-Type: text/plain\r\n"
    "Content-Length: 2\r\n"
    "Connection: keep-alive\r\n\r\n"
    "OK";

struct BenchResult {
    std::string mode;
    int cores;
    int pipeline;
    uint64_t total_reqs;
    double elapsed_s;
    double rps;
    double avg_us;
};

int make_reuseport_listener(uint16_t port) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int yes = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &yes, sizeof(yes));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(port);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || ::listen(fd, 128) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

uint16_t pick_free_port() {
    int fd = make_reuseport_listener(0);
    if (fd < 0) return 0;
    sockaddr_in addr{};
    socklen_t len = sizeof(addr);
    ::getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len);
    uint16_t port = ntohs(addr.sin_port);
    ::close(fd);
    return port;
}

void serve_conn(int cfd) noexcept {
    int yes = 1;
    ::setsockopt(cfd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));

    alignas(64) char rx[8192];
    alignas(64) char tx[8192];
    slabflux::transport::http_frame frame{};

    while (true) {
        ssize_t n = ::recv(cfd, rx, sizeof(rx), 0);
        if (n <= 0) break;

        size_t off = 0;
        size_t tx_len = 0;
        while (off < static_cast<size_t>(n)) {
            frame.total_bytes_consumed = 0;
            frame.consumed_in_state = 0;
            frame.internal_state = slabflux::transport::parser_state::METHOD;
            auto st = slabflux::transport::baremetal_parser::parse(
                std::string_view(rx + off, static_cast<size_t>(n) - off), frame);
            if (st != slabflux::transport::parser_status::OK || frame.total_bytes_consumed == 0) break;
            off += frame.total_bytes_consumed;
            if (tx_len + kOkResp.size() <= sizeof(tx)) {
                std::memcpy(tx + tx_len, kOkResp.data(), kOkResp.size());
                tx_len += kOkResp.size();
            }
        }
        if (tx_len > 0 && ::send(cfd, tx, tx_len, MSG_NOSIGNAL) <= 0) break;
    }
    ::close(cfd);
}

BenchResult run_case(const std::string& mode, int cores, int pipeline, uint64_t batches_per_core) {
    // One dedicated listener per worker (deterministic 1:1 thread-per-core mapping, zero accept contention)
    std::vector<int> lfds;
    std::vector<uint16_t> ports;
    lfds.reserve(static_cast<size_t>(cores));
    ports.reserve(static_cast<size_t>(cores));
    for (int c = 0; c < cores; ++c) {
        int lfd = make_reuseport_listener(0);
        sockaddr_in addr{};
        socklen_t len = sizeof(addr);
        ::getsockname(lfd, reinterpret_cast<sockaddr*>(&addr), &len);
        lfds.push_back(lfd);
        ports.push_back(ntohs(addr.sin_port));
    }

    std::vector<std::thread> servers;
    servers.reserve(static_cast<size_t>(cores));
    for (int c = 0; c < cores; ++c) {
        int lfd = lfds[static_cast<size_t>(c)];
        servers.emplace_back([lfd] {
            int cfd = ::accept(lfd, nullptr, nullptr);
            if (cfd >= 0) serve_conn(cfd);
            ::close(lfd);
        });
    }

    std::string req_batch;
    req_batch.reserve(kReq.size() * static_cast<size_t>(pipeline));
    for (int i = 0; i < pipeline; ++i) req_batch.append(kReq);
    const size_t expected_resp_bytes = kOkResp.size() * static_cast<size_t>(pipeline);

    std::atomic<uint64_t> total_reqs{0};
    auto t0 = std::chrono::steady_clock::now();

    std::vector<std::thread> clients;
    clients.reserve(static_cast<size_t>(cores));
    for (int c = 0; c < cores; ++c) {
        uint16_t port = ports[static_cast<size_t>(c)];
        clients.emplace_back([&, port] {
            int fd = ::socket(AF_INET, SOCK_STREAM, 0);
            int yes = 1;
            ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
            sockaddr_in dst{};
            dst.sin_family = AF_INET;
            dst.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            dst.sin_port = htons(port);
            if (::connect(fd, reinterpret_cast<sockaddr*>(&dst), sizeof(dst)) != 0) {
                ::close(fd);
                return;
            }
            char rx[8192];
            uint64_t ok = 0;
            for (uint64_t b = 0; b < batches_per_core; ++b) {
                if (::send(fd, req_batch.data(), req_batch.size(), MSG_NOSIGNAL) <= 0) break;
                size_t got = 0;
                while (got < expected_resp_bytes) {
                    ssize_t r = ::recv(fd, rx, std::min(sizeof(rx), expected_resp_bytes - got), 0);
                    if (r <= 0) break;
                    got += static_cast<size_t>(r);
                }
                if (got == expected_resp_bytes) ok += static_cast<uint64_t>(pipeline);
            }
            ::close(fd);
            total_reqs.fetch_add(ok, std::memory_order_relaxed);
        });
    }

    for (auto& t : clients) t.join();
    auto t1 = std::chrono::steady_clock::now();
    for (auto& t : servers) t.join();

    const double elapsed = std::chrono::duration<double>(t1 - t0).count();
    const uint64_t reqs = total_reqs.load();
    return {mode, cores, pipeline, reqs, elapsed, reqs / elapsed, (elapsed * 1e6) / (reqs ? reqs : 1)};
}

} // namespace

int main() {
    std::vector<BenchResult> results;
    results.push_back(run_case("keepalive_1c_p1", 1, 1, 40000));
    results.push_back(run_case("pipelined_1c_p16", 1, 16, 10000));
    results.push_back(run_case("reuseport_4c_p16", 4, 16, 10000));

    std::ofstream csv("slabflux-bench/results/b04_http_server.csv");
    csv << "mode,cores,pipeline,total_reqs,elapsed_s,req_per_sec,avg_us_per_req\n";
    std::printf("%-20s %5s %8s %10s %10s %12s %10s\n",
                "mode", "cores", "pipeline", "reqs", "elapsed_s", "req/s", "us/req");
    for (const auto& r : results) {
        std::printf("%-20s %5d %8d %10llu %10.4f %12.0f %10.3f\n",
                    r.mode.c_str(), r.cores, r.pipeline,
                    static_cast<unsigned long long>(r.total_reqs),
                    r.elapsed_s, r.rps, r.avg_us);
        csv << r.mode << ',' << r.cores << ',' << r.pipeline << ','
            << r.total_reqs << ',' << r.elapsed_s << ',' << r.rps << ',' << r.avg_us << '\n';
    }
    return 0;
}
