// SPDX-License-Identifier: GPL-3.0-or-later
#include "test_framework.h"
#include "nvn_banner.h"

NXTEST_GROUP(nvn_banner)

using namespace nxrt::nvn::be;

NXTEST(depth_uses_the_same_wind_inputs_as_colour) {
    ShaderInfo vs, fs;
    vs.hash = "927748617cc4b16a";
    fs.hash = "e66bea550a81c984";
    gpu::GraphicsKey key{};
    key.stage[0] = &vs;
    key.stage[1] = &fs;
    key.depth_format = VK_FORMAT_D32_SFLOAT_S8_UINT;
    key.attr_count = 4;
    key.attr[0] = {0, 0, 0, VK_FORMAT_R32G32B32_SFLOAT};
    key.attr[1] = {1, 0, 12, VK_FORMAT_R32G32_SFLOAT};
    key.attr[2] = {2, 0, 20, VK_FORMAT_R8G8B8A8_UNORM};
    key.attr[3] = {3, 0, 24, VK_FORMAT_R8G8B8A8_SNORM};

    auto unchanged = [](gpu::GraphicsKey other, int stride = 40) {
        const auto before = other;
        gpu::fix_banner_depth_layout(other, stride);
        CHECK_EQ(other.attr[2].offset, before.attr[2].offset);
        CHECK_EQ(other.attr[3].offset, before.attr[3].offset);
    };
    unchanged(key, 32);
    auto other = key;
    other.color_count = 1;
    unchanged(other);
    other = key;
    other.attr[3].offset = 28;
    unchanged(other);
    other = key;
    other.attr[2].binding = 1;
    unchanged(other);
    other = key;
    other.attr[1].format = VK_FORMAT_R16G16_SFLOAT;
    unchanged(other);
    other = key;
    other.stage[0] = &fs;
    unchanged(other);
    other = key;
    other.stage[1] = &vs;
    unchanged(other);

    gpu::fix_banner_depth_layout(key, 40);
    CHECK_EQ(key.attr[0].offset, 0);
    CHECK_EQ(key.attr[1].offset, 12);
    CHECK_EQ(key.attr[2].offset, 28);
    CHECK_EQ(key.attr[3].offset, 32);
    unchanged(key);
}
