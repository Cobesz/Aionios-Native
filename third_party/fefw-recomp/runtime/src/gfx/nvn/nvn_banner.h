// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>

#include "nvn_pipeline.h"

namespace nxrt::nvn::be::gpu {
// Colony 9 (#90). The close banners have two UV pairs. The depth pass describes the vertex
// as if it had only one, so the wind calculation reads UVs as colour and colour as normal.
// Match the colour pass on this layout only. Its EQUAL test then sees the same moving cloth.
// Stride is dynamic, but the corrected offsets must be part of the pipeline key.
inline void fix_banner_depth_layout(GraphicsKey& key, std::ptrdiff_t stride) {
    if (stride != 40 || key.attr_count != 4 || key.color_count || key.depth_format != VK_FORMAT_D32_SFLOAT_S8_UINT ||
        key.binding_instance[0] || key.xfb || key.stage[2] || !key.stage[0] || !key.stage[1] ||
        key.stage[0]->hash != "927748617cc4b16a" || key.stage[1]->hash != "e66bea550a81c984") return;

    constexpr KeyAttr layout[] = {
        {0, 0,  0, VK_FORMAT_R32G32B32_SFLOAT},
        {1, 0, 12, VK_FORMAT_R32G32_SFLOAT},
        {2, 0, 20, VK_FORMAT_R8G8B8A8_UNORM},
        {3, 0, 24, VK_FORMAT_R8G8B8A8_SNORM},
    };
    for (uint32_t i = 0; i < 4; ++i) {
        const auto& a = key.attr[i];
        if (a.location != i || a.binding != 0 || a.offset != layout[i].offset || a.format != layout[i].format) return;
    }
    key.attr[2].offset = 28;
    key.attr[3].offset = 32;
}
}  // namespace nxrt::nvn::be::gpu
