// SPDX-License-Identifier: GPL-3.0-or-later
// The plain fallback swapchain creation must not keep the destroyed FidelityFX proxy handle in oldSwapchain.
#include <cstdint>
#include "../src/gfx/extras/framegen_swapchain_info.h"
#include "test_framework.h"

NXTEST_GROUP(framegen_swapchain)

namespace {
struct CreateInfo {
    std::uint32_t width = 0, height = 0;
    const void* oldSwapchain = nullptr;
    std::uint32_t imageCount = 0;
};
}  // namespace

NXTEST(framegen_fallback_clears_old_swapchain) {
    CreateInfo ci;
    ci.width = 1280;
    ci.height = 720;
    ci.oldSwapchain = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x1234));
    ci.imageCount = 4;
    const CreateInfo plain = nxrt::extras::framegen_plain_swapchain_info(ci);
    CHECK(plain.width == 1280);
    CHECK(plain.height == 720);
    CHECK(plain.imageCount == 4);
    CHECK(plain.oldSwapchain == nullptr);
    CHECK(ci.oldSwapchain != nullptr);   // the caller's struct is left untouched
}
