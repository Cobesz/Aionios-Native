// SPDX-License-Identifier: GPL-3.0-or-later
// Frame generation shader permutations: the runtime passes render-resolution motion vectors (no
// ENABLE_DISPLAY_RESOLUTION_MOTION_VECTORS flag), so frameInterpolationGetPermutationBlobByIndex must select the
// LOW_RES_MOTION_VECTORS blobs, not the display-resolution ones. Only reconstruct_and_dilate differs; selecting the
// display-resolution blob made frame generation read motion vectors at display coordinates and blurred the
// top-left renderSize/displaySize part of the picture.
#include <cstddef>
#include <cstdint>

#include "../third_party/amd_ffx_framegen_sdk/Kits/FidelityFX/framegeneration/fsr3/internal/ffx_frameinterpolation_shaderblobs.h"
#include "test_framework.h"

NXTEST_GROUP(ffx_frameinterpolation_blobs)

NXTEST(ffx_frameinterpolation_low_res_motion_vectors_pick_their_own_blobs) {
    constexpr uint32_t kLowRes = 1u << 0;    // FRAMEINTERPOLATION_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS
    constexpr uint32_t kInverted = 1u << 2;  // FRAMEINTERPOLATION_SHADER_PERMUTATION_DEPTH_INVERTED
    FfxShaderBlob display0 = {}, low0 = {}, low1 = {}, display1 = {};
    CHECK(frameInterpolationGetPermutationBlobByIndex(FFX_FRAMEINTERPOLATION_PASS_RECONSTRUCT_AND_DILATE, 0, &display0) == FFX_OK);
    CHECK(frameInterpolationGetPermutationBlobByIndex(FFX_FRAMEINTERPOLATION_PASS_RECONSTRUCT_AND_DILATE, kLowRes, &low0) == FFX_OK);
    CHECK(frameInterpolationGetPermutationBlobByIndex(FFX_FRAMEINTERPOLATION_PASS_RECONSTRUCT_AND_DILATE, kLowRes | kInverted, &low1) == FFX_OK);
    CHECK(frameInterpolationGetPermutationBlobByIndex(FFX_FRAMEINTERPOLATION_PASS_RECONSTRUCT_AND_DILATE, kInverted, &display1) == FFX_OK);
    CHECK(display0.data != nullptr && display0.size > 0);
    CHECK(low0.data != nullptr && low0.size > 0);
    CHECK(low1.data != nullptr && low1.size > 0);
    CHECK(display1.data != nullptr && display1.size > 0);
    CHECK(low0.data != display0.data);
    CHECK(low1.data != display1.data);
    CHECK(low1.data != low0.data);
    CHECK(display1.data != display0.data);
}

NXTEST(ffx_frameinterpolation_every_pass_has_a_low_res_blob) {
    constexpr uint32_t kLowRes = 1u << 0;
    constexpr uint32_t kInverted = 1u << 2;
    for (int pass = 0; pass < static_cast<int>(FFX_FRAMEINTERPOLATION_PASS_COUNT); ++pass) {
        for (uint32_t options : {kLowRes, kLowRes | kInverted}) {
            FfxShaderBlob blob = {};
            CHECK(frameInterpolationGetPermutationBlobByIndex(static_cast<FfxFrameInterpolationPass>(pass), options, &blob) == FFX_OK);
            CHECK(blob.data != nullptr && blob.size > 0);
        }
    }
}
