// SPDX-License-Identifier: GPL-3.0-or-later
// FidelityFX Vulkan memory selection: never choose protected/device-coherent types, require every requested flag,
// and keep the host-visible fallback for unified-memory GPUs.
#include <cstdint>
#include <vulkan/vulkan.h>
#include "../third_party/amd_ffx_framegen_sdk/linux/ffx_memory_policy.h"
#include "test_framework.h"

NXTEST_GROUP(ffx_memory_policy)

NXTEST(ffx_memory_skips_protected_types_like_radeon_780m_probe) {
    // RADV 26.3.3 on the Radeon 780M offered types 0 (device local), 7 and 9 (device local, protected).
    VkMemoryType types[10] = {};
    types[0].propertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    types[7].propertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_PROTECTED_BIT;
    types[9].propertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_PROTECTED_BIT;
    VkMemoryPropertyFlags out = 0;
    const uint32_t idx = nxrt::ffx::select_memory_type(types, 10, 0x3ffu, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, out);
    CHECK(idx == 0);
    CHECK(out == VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
}

NXTEST(ffx_memory_requires_all_requested_flags) {
    // A type that only has one of the requested flags is not eligible.
    VkMemoryType types[3] = {};
    types[0].propertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    types[1].propertyFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    types[2].propertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    VkMemoryPropertyFlags out = 0;
    const uint32_t idx = nxrt::ffx::select_memory_type(
        types, 3, 0x7u, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, out);
    CHECK(idx == 2);
    CHECK(out == (VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT));

    // Device-local only: type 0 is chosen (not host-visible type 2).
    out = 0;
    CHECK(nxrt::ffx::select_memory_type(types, 3, 0x7u, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, out) == 0);
    // Mask excludes type 0 -> type 2 is only offered as the unified-memory fallback.
    out = 0;
    CHECK(nxrt::ffx::select_memory_type(types, 3, 0x6u, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, out) == 2);
    // Mask excludes every eligible type.
    out = 0;
    CHECK(nxrt::ffx::select_memory_type(types, 3, 0x1u, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, out) == UINT32_MAX);
}

NXTEST(ffx_memory_skips_device_coherent_amd_types) {
    VkMemoryType types[2] = {};
    types[0].propertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD;
    types[1].propertyFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    VkMemoryPropertyFlags out = 0;
    CHECK(nxrt::ffx::select_memory_type(types, 2, 0x3u, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, out) == 1);
}

NXTEST(ffx_memory_prefers_host_coherent_when_host_visible_requested) {
    VkMemoryType types[3] = {};
    types[0].propertyFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    types[1].propertyFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    types[2].propertyFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    VkMemoryPropertyFlags out = 0;
    CHECK(nxrt::ffx::select_memory_type(types, 3, 0x7u, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, out) == 1);
}
