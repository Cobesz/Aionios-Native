// SPDX-License-Identifier: GPL-3.0-or-later
// Swapchain creation info for the plain fallback after the FidelityFX proxy swapchain was destroyed: the old proxy
// handle must never be passed to the driver as oldSwapchain.
#pragma once

namespace nxrt::extras {

template <typename T>
inline T framegen_plain_swapchain_info(const T& ci) {
    T plain = ci;
    plain.oldSwapchain = nullptr;
    return plain;
}

}  // namespace nxrt::extras
