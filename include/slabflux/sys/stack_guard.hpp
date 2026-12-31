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
 
#pragma once

#include <sys/mman.h>
#include <cstring>
#include <cstddef>
#include "slabflux/core/hot_path_alignment.hpp"

namespace slabflux::sys {

    /**
     * @class stack_guard
     * @brief Stack Pre-faulting and Locking.
     * @details Prevents runtime page faults during heavy recursion or local 
     * allocations by pre-allocating physical frames for the stack.
     */
    class stack_guard {
    public:
        /**
         * @brief Pre-faults the stack to the specified size.
         * @param stack_size_kb The amount of stack memory to "warm up" (clamped to 16 MiB).
         */
        static SLAB_FORCE_INLINE void pre_fault_stack(size_t stack_size_kb) noexcept {
            // Clamp to a safe upper bound to avoid overflowing default OS thread stacks.
            const size_t clamped_kb = (stack_size_kb > 16384) ? 16384 : stack_size_kb;
            const size_t pages = (clamped_kb + 3) / 4;
            touch_pages(pages);

            // Lock the entire process memory to prevent swapping
            ::mlockall(MCL_CURRENT | MCL_FUTURE);
        }

    private:
        [[gnu::noinline]] static void touch_pages(size_t pages_remaining) noexcept {
            if (pages_remaining == 0) return;
            volatile char page[4096];
            page[0] = 0;
            page[4095] = 0;
            touch_pages(pages_remaining - 1);
            // Prevent tail-call optimization so all frames remain live until deepest page is touched.
            page[0] = page[4095];
        }
    };
}