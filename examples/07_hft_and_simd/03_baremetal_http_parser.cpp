/**
 * @file 03_baremetal_http_parser.cpp
 * @brief Zero-copy fused AVX-512 / AVX2 HTTP/1.1 request parsing.
 */

#include <cstdio>
#include <string_view>

#include "slabflux/transport/baremetal_parser.hpp"

int main() {
    constexpr std::string_view raw_http =
        "POST /api/v1/orders HTTP/1.1\r\n"
        "Host: trade.example.com\r\n"
        "Content-Length: 12\r\n\r\n"
        "{\"qty\":1000}";

    slabflux::transport::http_frame frame{};
    auto status = slabflux::transport::baremetal_parser::parse(raw_http, frame);
    if (status != slabflux::transport::parser_status::OK) {
        std::fprintf(stderr, "HTTP parse failed\n");
        return 1;
    }

    std::printf("Parsed HTTP/1.1: method=%.*s uri=%.*s headers=%zu content_length=%zu\n",
                static_cast<int>(frame.method.size()), frame.method.data(),
                static_cast<int>(frame.uri.size()), frame.uri.data(),
                frame.header_count,
                frame.content_length);
    return 0;
}
