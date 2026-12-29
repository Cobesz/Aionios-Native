// SPDX-License-Identifier: GPL-3.0-or-later
// Memory-type selection policy for the FidelityFX Vulkan backend (SDK v2.4.0, patched for Aionios Native's Linux runtime).
// Separated so the protected/device-coherent/flag/unified-memory rules can be unit-tested without a Vulkan device.
#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>

namespace nxrt::ffx {

inline uint32_t select_memory_type(const VkMemoryType* types, uint32_t count, uint32_t memoryTypeBits,
                                   VkMemoryPropertyFlags requested, VkMemoryPropertyFlags& outProperties) {
    uint32_t best = UINT32_MAX;
    uint32_t visibleFallback = UINT32_MAX;
    for (uint32_t i = 0; i < count; ++i) {
        const VkMemoryPropertyFlags flags = types[i].propertyFlags;
        if (!(memoryTypeBits & (1u << i))) continue;
        // Every requested flag must be present (upstream accepted any of them).
        if ((flags & requested) != requested) continue;
        // Device-coherent AMD types need VK_AMD_device_coherent_memory enabled; the runtime does not enable it.
        if (flags & VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD) continue;
        // Protected memory is encrypted and only accepts protected resources (RADV offers it to every resource).
        if (flags & VK_MEMORY_PROPERTY_PROTECTED_BIT) continue;
        // For plain device-local requests prefer the non-host-visible heap; keep a host-visible fallback for unified memory.
        if (requested == VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT && (flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
            if (visibleFallback == UINT32_MAX) visibleFallback = i;
            continue;
        }
        best = i;
        outProperties = flags;
        if ((requested & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) && (flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))
            return best;
    }
    if (best == UINT32_MAX && visibleFallback != UINT32_MAX) {
        best = visibleFallback;
        outProperties = types[visibleFallback].propertyFlags;
    }
    return best;
}

}  // namespace nxrt::ffx
