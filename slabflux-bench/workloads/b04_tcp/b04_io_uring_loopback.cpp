#include <arpa/inet.h>
#include <liburing.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <thread>
#include <vector>

namespace {

inline uint64_t now_ns() noexcept {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
}

inline uint32_t fnv1a(const uint8_t* p, size_t n) noexcept {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

int make_listen_socket(uint16_t& port_out) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int yes = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return -1;
    }
    socklen_t len = sizeof(addr);
    if (::getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len) != 0) {
        ::close(fd);
        return -1;
    }
    port_out = ntohs(addr.sin_port);
    if (::listen(fd, 16) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

int connect_loopback(uint16_t port) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int yes = 1;
    ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(port);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

bool posix_recv_exact(int fd, uint8_t* buf, size_t n) {
    size_t got = 0;
    while (got < n) {
        ssize_t r = ::recv(fd, buf + got, n - got, 0);
        if (r <= 0) return false;
        got += static_cast<size_t>(r);
    }
    return true;
}

bool posix_send_exact(int fd, const uint8_t* buf, size_t n) {
    size_t sent = 0;
    while (sent < n) {
        ssize_t r = ::send(fd, buf + sent, n - sent, MSG_NOSIGNAL);
        if (r <= 0) return false;
        sent += static_cast<size_t>(r);
    }
    return true;
}

bool uring_op_exact(io_uring& ring, int fd, uint8_t* buf, size_t n, bool is_send) {
    size_t done = 0;
    while (done < n) {
        io_uring_sqe* sqe = io_uring_get_sqe(&ring);
        if (!sqe) return false;
        if (is_send) {
            io_uring_prep_send(sqe, fd, buf + done, n - done, MSG_NOSIGNAL);
        } else {
            io_uring_prep_recv(sqe, fd, buf + done, n - done, 0);
        }
        int sub = io_uring_submit(&ring);
        if (sub < 0) return false;
        io_uring_cqe* cqe = nullptr;
        int wait = io_uring_wait_cqe(&ring, &cqe);
        if (wait < 0 || !cqe) return false;
        int res = cqe->res;
        io_uring_cqe_seen(&ring, cqe);
        if (res <= 0) return false;
        done += static_cast<size_t>(res);
    }
    return true;
}

struct Stats {
    const char* impl;
    size_t payload;
    size_t iters;
    uint64_t p50, p95, p99, p999, max_ns;
    double mean_ns;
    uint64_t errors;
};

Stats calc_stats(const char* impl, size_t payload, std::vector<uint64_t>& lats, uint64_t errs) {
    std::sort(lats.begin(), lats.end());
    auto at = [&](double p) -> uint64_t {
        return lats[static_cast<size_t>(p * static_cast<double>(lats.size() - 1))];
    };
    double sum = 0.0;
    for (uint64_t v : lats) sum += static_cast<double>(v);
    return {impl, payload, lats.size(), at(0.50), at(0.95), at(0.99), at(0.999), lats.back(), sum / lats.size(), errs};
}

Stats run_posix(size_t payload, size_t warmup, size_t iters) {
    uint16_t port = 0;
    int lfd = make_listen_socket(port);
    if (lfd < 0) return {"posix_tcp_loopback", payload, 0, 0, 0, 0, 0, 0, 0.0, 1};

    std::thread server([&] {
        int cfd = ::accept(lfd, nullptr, nullptr);
        if (cfd < 0) return;
        int yes = 1;
        ::setsockopt(cfd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
        std::vector<uint8_t> buf(payload);
        for (size_t i = 0; i < warmup + iters; ++i) {
            if (!posix_recv_exact(cfd, buf.data(), payload)) break;
            if (!posix_send_exact(cfd, buf.data(), payload)) break;
        }
        ::close(cfd);
    });

    int fd = connect_loopback(port);
    std::vector<uint8_t> tx(payload), rx(payload);
    std::vector<uint64_t> lats(iters, 0);
    uint64_t errs = 0;
    for (size_t i = 0; i < warmup + iters; ++i) {
        uint64_t seq = i;
        std::memcpy(tx.data(), &seq, sizeof(seq));
        uint32_t csum = fnv1a(tx.data(), payload - 4);
        std::memcpy(tx.data() + payload - 4, &csum, 4);
        uint64_t t0 = now_ns();
        bool ok = posix_send_exact(fd, tx.data(), payload) && posix_recv_exact(fd, rx.data(), payload);
        uint64_t t1 = now_ns();
        if (!ok || std::memcmp(tx.data(), rx.data(), payload) != 0) ++errs;
        if (i >= warmup) lats[i - warmup] = t1 - t0;
    }
    ::close(fd);
    server.join();
    ::close(lfd);
    return calc_stats("posix_tcp_loopback", payload, lats, errs);
}

Stats run_uring(size_t payload, size_t warmup, size_t iters) {
    io_uring client_ring{}, server_ring{};
    if (io_uring_queue_init(16, &client_ring, 0) < 0) {
        return {"io_uring_tcp_loopback", payload, 0, 0, 0, 0, 0, 0, 0.0, 1};
    }
    if (io_uring_queue_init(16, &server_ring, 0) < 0) {
        io_uring_queue_exit(&client_ring);
        return {"io_uring_tcp_loopback", payload, 0, 0, 0, 0, 0, 0, 0.0, 1};
    }

    uint16_t port = 0;
    int lfd = make_listen_socket(port);
    if (lfd < 0) {
        io_uring_queue_exit(&server_ring);
        io_uring_queue_exit(&client_ring);
        return {"io_uring_tcp_loopback", payload, 0, 0, 0, 0, 0, 0, 0.0, 1};
    }

    std::thread server([&] {
        int cfd = ::accept(lfd, nullptr, nullptr);
        if (cfd < 0) return;
        int yes = 1;
        ::setsockopt(cfd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
        std::vector<uint8_t> buf(payload);
        for (size_t i = 0; i < warmup + iters; ++i) {
            if (!uring_op_exact(server_ring, cfd, buf.data(), payload, false)) break;
            if (!uring_op_exact(server_ring, cfd, buf.data(), payload, true)) break;
        }
        ::close(cfd);
    });

    int fd = connect_loopback(port);
    std::vector<uint8_t> tx(payload), rx(payload);
    std::vector<uint64_t> lats(iters, 0);
    uint64_t errs = 0;
    for (size_t i = 0; i < warmup + iters; ++i) {
        uint64_t seq = i;
        std::memcpy(tx.data(), &seq, sizeof(seq));
        uint32_t csum = fnv1a(tx.data(), payload - 4);
        std::memcpy(tx.data() + payload - 4, &csum, 4);
        uint64_t t0 = now_ns();
        bool ok = uring_op_exact(client_ring, fd, tx.data(), payload, true) &&
                  uring_op_exact(client_ring, fd, rx.data(), payload, false);
        uint64_t t1 = now_ns();
        if (!ok || std::memcmp(tx.data(), rx.data(), payload) != 0) ++errs;
        if (i >= warmup) lats[i - warmup] = t1 - t0;
    }
    ::close(fd);
    server.join();
    ::close(lfd);
    io_uring_queue_exit(&server_ring);
    io_uring_queue_exit(&client_ring);
    return calc_stats("io_uring_tcp_loopback", payload, lats, errs);
}

} // namespace

int main() {
    constexpr size_t kWarmup = 1000;
    constexpr size_t kIters = 20000;
    constexpr size_t kSizes[] = {64, 256, 1024, 4096};

    std::ofstream csv("slabflux-bench/results/b04_io_uring_loopback.csv");
    csv << "impl,payload_bytes,iters,mean_ns,p50_ns,p95_ns,p99_ns,p999_ns,max_ns,errors\n";
    std::printf("%-24s %7s %7s %8s %7s %7s %7s %8s %9s %5s\n",
                "impl", "bytes", "iters", "mean_ns", "p50", "p95", "p99", "p99.9", "max_ns", "errs");

    uint64_t total_errs = 0;
    for (size_t sz : kSizes) {
        for (Stats s : {run_posix(sz, kWarmup, kIters), run_uring(sz, kWarmup, kIters)}) {
            std::printf("%-24s %7zu %7zu %8.1f %7llu %7llu %7llu %8llu %9llu %5llu\n",
                        s.impl, s.payload, s.iters, s.mean_ns,
                        static_cast<unsigned long long>(s.p50),
                        static_cast<unsigned long long>(s.p95),
                        static_cast<unsigned long long>(s.p99),
                        static_cast<unsigned long long>(s.p999),
                        static_cast<unsigned long long>(s.max_ns),
                        static_cast<unsigned long long>(s.errors));
            csv << s.impl << ',' << s.payload << ',' << s.iters << ',' << s.mean_ns << ','
                << s.p50 << ',' << s.p95 << ',' << s.p99 << ',' << s.p999 << ',' << s.max_ns << ',' << s.errors << '\n';
            total_errs += s.errors;
        }
    }
    return total_errs == 0 ? 0 : 1;
}
