// SPDX-License-Identifier: GPL-3.0-or-later
// Memory-type selection policy for the FidelityFX Vulkan backend and its frame-generation swapchain (SDK v2.4.0,
// patched for Aionios Native's Linux runtime). Separated so the protected/device-coherent/flag/unified-memory rules
// can be unit-tested without a Vulkan device.
#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>

namespace nxrt::ffx {

// Picks a Vulkan memory type index from `types` (count entries, `memoryTypeBits` = the eligibility mask, one bit per
// index). Returns UINT32_MAX when no type is usable (never silently falls back to index 0).
// - Every bit in `required` must be present.
// - Protected memory is skipped: only protected resources may be bound to it (VUID-vkBindImageMemory-None-01902).
// - AMD device-coherent (uncached) memory is skipped: it needs VK_AMD_device_coherent_memory enabled on the device.
// - A type satisfying `preferred` is returned immediately; otherwise the first eligible type is returned.
// - For a plain DEVICE_LOCAL request, host-visible device-local types are kept only as a fallback for unified memory.
inline uint32_t select_memory_type(const VkMemoryType* types, uint32_t count, uint32_t memoryTypeBits,
                                   VkMemoryPropertyFlags required, VkMemoryPropertyFlags preferred,
                                   VkMemoryPropertyFlags& outProperties) {
    uint32_t first = UINT32_MAX;
    uint32_t visibleFallback = UINT32_MAX;
    for (uint32_t i = 0; i < count && i < 32; ++i) {
        const VkMemoryPropertyFlags flags = types[i].propertyFlags;
        if (!(memoryTypeBits & (1u << i))) continue;
        if ((flags & required) != required) continue;
        if (flags & (VK_MEMORY_PROPERTY_PROTECTED_BIT | VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD)) continue;
        if (required == VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT && (flags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
            if (visibleFallback == UINT32_MAX) visibleFallback = i;
            continue;
        }
        if (first == UINT32_MAX) first = i;
        const bool preferredMatch = preferred != 0 ? (flags & preferred) == preferred
                                                   : ((required & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) &&
                                                      (flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT));
        if (preferredMatch) {
            outProperties = flags;
            return i;
        }
    }
    if (first != UINT32_MAX) {
        outProperties = types[first].propertyFlags;
        return first;
    }
    if (visibleFallback != UINT32_MAX) {
        outProperties = types[visibleFallback].propertyFlags;
        return visibleFallback;
    }
    return UINT32_MAX;
}

// Convenience overload for callers without preferred flags.
inline uint32_t select_memory_type(const VkMemoryType* types, uint32_t count, uint32_t memoryTypeBits,
                                   VkMemoryPropertyFlags required, VkMemoryPropertyFlags& outProperties) {
    return select_memory_type(types, count, memoryTypeBits, required, 0, outProperties);
}

}  // namespace nxrt::ffx
