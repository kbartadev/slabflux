/*
 * SPDX-License-Identifier: LicenseRef-SlabFlux-Source-Available
 * @file ip_spatial_defragmenter_ipv6.hpp
 * @brief Zero-Allocation IPv6 IP Defragmenter.
 */

#pragma once

#include <cstdint>
#include <cstring>
#include <string_view>
#include <vector>
#include "slabflux/core/endian.hpp"
#include "slabflux/core/hot_path_alignment.hpp"
#include "slabflux/core/mpsc_pool.hpp"
#include "slabflux/net/raw_tcp_ipv6_frame.hpp" // For raw_ipv6_header
#include <rte_mbuf.h>

namespace slabflux::net {

    // IPv6 doesn't have a direct "iphdr" equivalent for the reassembled payload.
    // Instead, we'll store the raw IPv6 frame header for the reassembled mbuf.
    using raw_ipv6_header = raw_tcp_ipv6_frame; // Use existing header structure

    /**
     * @brief Zero-allocation IPv6 IP Defragmenter.
     * @details Reassembles fragmented IPv6 datagrams using an in-place spatial matrix.
     * Works with mbufs directly to prevent heap allocation.
     * @tparam MaxConcurrentFrags The maximum number of concurrent fragment streams.
     */
    template <size_t MaxConcurrentFrags = 1024>
    class alignas(core::CACHE_LINE_SIZE) ip_spatial_defragmenter_ipv6 {
    private:
        struct alignas(64) frag_entry {
            uint64_t src_ip[2]{0, 0};
            uint64_t dst_ip[2]{0, 0};
            uint32_t frag_id{0};
            bool active{false};
            
            uint32_t total_expected_length{0};
            uint32_t current_bytes_received{0};
            uint32_t highest_byte_received{0};
            uint64_t first_active_ts{0};

            uint64_t presence_mask[1024]{0}; // 1 bit per byte bounding exactly 64KB
            alignas(64) char buffer[65536];
            
            uint32_t header_len{0};
            uint8_t next_header{0};
            char original_header[128]{0};
        };

        frag_entry slots_[MaxConcurrentFrags];

    public:
        ip_spatial_defragmenter_ipv6() {
            std::memset(slots_, 0, sizeof(slots_));
        }

        /**
         * @brief Processes an incoming IPv6 fragment.
         */
        SLAB_HOT raw_ipv6_header* process_fragment(const raw_ipv6_header* hdr, size_t physical_length, uint64_t now) noexcept {
            // Bounds guard: must contain Ethernet (14) + IPv6 fixed header (40)
            if (SL_EXPECT_FALSE(!hdr || physical_length < 54)) return nullptr;
            const char* data = reinterpret_cast<const char*>(hdr);
            uint32_t l4_offset = 54;
            uint8_t nxt_hdr = hdr->ipv6_nxt;
            uint32_t frag_offset_val = 0;
            uint32_t frag_id = 0;
            bool more_fragments = false;
            
            // Bounded extension-header walk with unsigned length to prevent signed infinite-loop DoS
            // and cap l4_offset <= 128 to match slot.original_header[128].
            for (int hop = 0; hop < 8 && nxt_hdr != 6 && nxt_hdr != 17 && nxt_hdr != 59; ++hop) {
                if (SL_EXPECT_FALSE(l4_offset > 128 || l4_offset + 8 > physical_length)) return nullptr;
                if (nxt_hdr == 44) {
                    uint16_t raw_fo = 0;
                    uint32_t raw_fid = 0;
                    std::memcpy(&raw_fo, data + l4_offset + 2, 2);
                    std::memcpy(&raw_fid, data + l4_offset + 4, 4);
                    frag_offset_val = core::endian::network_to_host16(raw_fo);
                    more_fragments = (frag_offset_val & 1) != 0;
                    frag_id = core::endian::network_to_host32(raw_fid);
                    break;
                }
                nxt_hdr = static_cast<uint8_t>(data[l4_offset]);
                uint32_t ext_len = (static_cast<uint32_t>(static_cast<uint8_t>(data[l4_offset + 1])) + 1u) * 8u;
                if (SL_EXPECT_FALSE(ext_len > 128u - (l4_offset - 54u))) return nullptr;
                l4_offset += ext_len;
            }
            
            if (nxt_hdr != 44 || l4_offset > 128 || l4_offset + 8 > physical_length) return nullptr;
            
            uint8_t unfrag_nxt_hdr = static_cast<uint8_t>(data[l4_offset]);
            uint32_t offset_bytes = frag_offset_val & 0xFFF8u;
            uint32_t header_len = l4_offset + 8u; // Length up to and including Frag Header
            uint16_t ipv6_plen = core::endian::network_to_host16(hdr->ipv6_plen);
            uint32_t ip_end = 54u + static_cast<uint32_t>(ipv6_plen);
            if (SL_EXPECT_FALSE(physical_length < ip_end || header_len >= ip_end)) return nullptr;
            uint32_t payload_len = ip_end - header_len;
            
            if (SL_EXPECT_FALSE(payload_len == 0 || offset_bytes + payload_len > 65535u)) return nullptr;
            
            uint64_t mix = hdr->ipv6_src[0] ^ hdr->ipv6_src[1] ^ hdr->ipv6_dst[0] ^ hdr->ipv6_dst[1] ^ frag_id;
            uint32_t hash = static_cast<uint32_t>(mix ^ (mix >> 32)) & (MaxConcurrentFrags - 1);
            
            frag_entry* target_slot = nullptr;
            for (size_t i = 0; i < 8; ++i) {
                uint32_t idx = (hash + i) & (MaxConcurrentFrags - 1);
                auto& slot = slots_[idx];
                
                if (slot.active && (now >= slot.first_active_ts && now - slot.first_active_ts <= 30000) &&
                    slot.frag_id == frag_id &&
                    slot.src_ip[0] == hdr->ipv6_src[0] && slot.src_ip[1] == hdr->ipv6_src[1] &&
                    slot.dst_ip[0] == hdr->ipv6_dst[0] && slot.dst_ip[1] == hdr->ipv6_dst[1]) {
                    target_slot = &slot;
                    break;
                }
                
                if (!slot.active || now < slot.first_active_ts || (now - slot.first_active_ts > 30000)) {
                    std::memset(&slot, 0, offsetof(frag_entry, buffer));
                    slot.src_ip[0] = hdr->ipv6_src[0]; slot.src_ip[1] = hdr->ipv6_src[1];
                    slot.dst_ip[0] = hdr->ipv6_dst[0]; slot.dst_ip[1] = hdr->ipv6_dst[1];
                    slot.frag_id = frag_id;
                    slot.active = true;
                    slot.first_active_ts = now;
                    slot.header_len = l4_offset; // Unfragmentable part
                    slot.next_header = unfrag_nxt_hdr;
                    std::memcpy(slot.original_header, data, std::min<uint32_t>(l4_offset, 128));
                    target_slot = &slot;
                    break;
                }
            }
            
            if (!target_slot) return nullptr;
            auto& slot = *target_slot;
            
            uint32_t start_word = offset_bytes / 64;
            uint32_t end_word = (offset_bytes + payload_len) / 64;
            uint32_t start_bit = offset_bytes % 64;
            uint32_t end_bit = (offset_bytes + payload_len) % 64;

            if (start_word == end_word) {
                uint64_t mask = (payload_len == 64) ? ~0ULL : (((1ULL << payload_len) - 1) << start_bit);
                if (slot.presence_mask[start_word] & mask) return nullptr; // Overlap Drop
                slot.presence_mask[start_word] |= mask;
            } else {
                // Two-pass check-then-set prevents partial overlap poisoning of presence_mask
                uint64_t start_mask = ~0ULL << start_bit;
                if (slot.presence_mask[start_word] & start_mask) return nullptr;
                for (uint32_t i = start_word + 1; i < end_word; ++i) {
                    if (slot.presence_mask[i] != 0) return nullptr;
                }
                if (end_bit > 0 && (slot.presence_mask[end_word] & ((1ULL << end_bit) - 1))) return nullptr;

                slot.presence_mask[start_word] |= start_mask;
                for (uint32_t i = start_word + 1; i < end_word; ++i) {
                    slot.presence_mask[i] = ~0ULL;
                }
                if (end_bit > 0) {
                    slot.presence_mask[end_word] |= (1ULL << end_bit) - 1;
                }
            }

            std::memcpy(slot.buffer + offset_bytes, data + header_len, payload_len);
            slot.current_bytes_received += payload_len;
            
            if (offset_bytes + payload_len > slot.highest_byte_received) {
                slot.highest_byte_received = offset_bytes + payload_len;
            }

            if (!more_fragments) {
                slot.total_expected_length = offset_bytes + payload_len;
            }
            
            if (slot.total_expected_length > 0 && slot.current_bytes_received == slot.total_expected_length && slot.highest_byte_received == slot.total_expected_length) {
                slot.active = false;
                alignas(64) static thread_local char reassembled[65536 + 128];
                
                std::memcpy(reassembled, slot.original_header, slot.header_len);
                std::memcpy(reassembled + slot.header_len, slot.buffer, slot.total_expected_length);
                
                auto* final_hdr = reinterpret_cast<raw_tcp_ipv6_frame*>(reassembled);
                final_hdr->ipv6_plen = core::endian::host_to_network16(slot.header_len - 54 + slot.total_expected_length);
                
                if (slot.header_len == 54) final_hdr->ipv6_nxt = slot.next_header;
                else reassembled[slot.header_len - 8] = slot.next_header; 
                
                return final_hdr;
            }
            return nullptr;
        }
    };
} // namespace slabflux::net