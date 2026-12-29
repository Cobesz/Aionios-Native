// Generated from the MIT-licensed FidelityFX SDK 2.4.0 sources.
// Do not edit. Build output from AMD's HLSL, not a shipped asset.
#include "ffx_fsr3upscaler_shaderblobs.h"


extern const FfxShaderBlob prepare_inputs_h0_d0;

extern const FfxShaderBlob prepare_inputs_h0_d1;

extern const FfxShaderBlob prepare_inputs_h1_d0;

extern const FfxShaderBlob prepare_inputs_h1_d1;

extern const FfxShaderBlob luma_pyramid_h0_d0;

extern const FfxShaderBlob luma_pyramid_h0_d1;

extern const FfxShaderBlob luma_pyramid_h1_d0;

extern const FfxShaderBlob luma_pyramid_h1_d1;

extern const FfxShaderBlob shading_change_pyramid_h0_d0;

extern const FfxShaderBlob shading_change_pyramid_h0_d1;

extern const FfxShaderBlob shading_change_pyramid_h1_d0;

extern const FfxShaderBlob shading_change_pyramid_h1_d1;

extern const FfxShaderBlob shading_change_h0_d0;

extern const FfxShaderBlob shading_change_h0_d1;

extern const FfxShaderBlob shading_change_h1_d0;

extern const FfxShaderBlob shading_change_h1_d1;

extern const FfxShaderBlob prepare_reactivity_h0_d0;

extern const FfxShaderBlob prepare_reactivity_h0_d1;

extern const FfxShaderBlob prepare_reactivity_h1_d0;

extern const FfxShaderBlob prepare_reactivity_h1_d1;

extern const FfxShaderBlob luma_instability_h0_d0;

extern const FfxShaderBlob luma_instability_h0_d1;

extern const FfxShaderBlob luma_instability_h1_d0;

extern const FfxShaderBlob luma_instability_h1_d1;

extern const FfxShaderBlob rcas_h0_d0;

extern const FfxShaderBlob rcas_h0_d1;

extern const FfxShaderBlob rcas_h1_d0;

extern const FfxShaderBlob rcas_h1_d1;

extern const FfxShaderBlob debug_view_h0_d0;

extern const FfxShaderBlob debug_view_h0_d1;

extern const FfxShaderBlob debug_view_h1_d0;

extern const FfxShaderBlob debug_view_h1_d1;

extern const FfxShaderBlob generate_reactive_h0_d0;

extern const FfxShaderBlob generate_reactive_h0_d1;

extern const FfxShaderBlob generate_reactive_h1_d0;

extern const FfxShaderBlob generate_reactive_h1_d1;

extern const FfxShaderBlob accumulate_h0_d0_l0;

extern const FfxShaderBlob accumulate_sharpen_h0_d0_l0;

extern const FfxShaderBlob accumulate_h0_d0_l1;

extern const FfxShaderBlob accumulate_sharpen_h0_d0_l1;

extern const FfxShaderBlob accumulate_h0_d1_l0;

extern const FfxShaderBlob accumulate_sharpen_h0_d1_l0;

extern const FfxShaderBlob accumulate_h0_d1_l1;

extern const FfxShaderBlob accumulate_sharpen_h0_d1_l1;

extern const FfxShaderBlob accumulate_h1_d0_l0;

extern const FfxShaderBlob accumulate_sharpen_h1_d0_l0;

extern const FfxShaderBlob accumulate_h1_d0_l1;

extern const FfxShaderBlob accumulate_sharpen_h1_d0_l1;

extern const FfxShaderBlob accumulate_h1_d1_l0;

extern const FfxShaderBlob accumulate_sharpen_h1_d1_l0;

extern const FfxShaderBlob accumulate_h1_d1_l1;

extern const FfxShaderBlob accumulate_sharpen_h1_d1_l1;


extern "C" FfxErrorCode fsr3UpscalerGetPermutationBlobByIndex(
    FfxFsr3UpscalerPass passId, uint32_t permutationOptions, FfxShaderBlob* outBlob)
{
    const bool lanczos = (permutationOptions & (1u << 0)) != 0;
    const bool hdr = (permutationOptions & (1u << 1)) != 0;
    const bool low_res = (permutationOptions & (1u << 2)) != 0;
    const bool jittered = (permutationOptions & (1u << 3)) != 0;
    const bool inv = (permutationOptions & (1u << 4)) != 0;
    const bool sharpen = (permutationOptions & (1u << 5)) != 0;
    const uint32_t known = 0xffu;
    if ((permutationOptions & ~known) != 0 || !low_res || jittered)
        return FFX_ERROR_INVALID_ARGUMENT;
    const bool sharpenPass = passId == FFX_FSR3UPSCALER_PASS_ACCUMULATE_SHARPEN;
    if (sharpen != sharpenPass)
        return FFX_ERROR_INVALID_ARGUMENT;
    const FfxShaderBlob* blob = nullptr;
    switch (passId)
    {
        case FFX_FSR3UPSCALER_PASS_PREPARE_INPUTS: blob = hdr ? (inv ? &prepare_inputs_h1_d1 : &prepare_inputs_h1_d0) : (inv ? &prepare_inputs_h0_d1 : &prepare_inputs_h0_d0); break;
        case FFX_FSR3UPSCALER_PASS_LUMA_PYRAMID: blob = hdr ? (inv ? &luma_pyramid_h1_d1 : &luma_pyramid_h1_d0) : (inv ? &luma_pyramid_h0_d1 : &luma_pyramid_h0_d0); break;
        case FFX_FSR3UPSCALER_PASS_SHADING_CHANGE_PYRAMID: blob = hdr ? (inv ? &shading_change_pyramid_h1_d1 : &shading_change_pyramid_h1_d0) : (inv ? &shading_change_pyramid_h0_d1 : &shading_change_pyramid_h0_d0); break;
        case FFX_FSR3UPSCALER_PASS_SHADING_CHANGE: blob = hdr ? (inv ? &shading_change_h1_d1 : &shading_change_h1_d0) : (inv ? &shading_change_h0_d1 : &shading_change_h0_d0); break;
        case FFX_FSR3UPSCALER_PASS_PREPARE_REACTIVITY: blob = hdr ? (inv ? &prepare_reactivity_h1_d1 : &prepare_reactivity_h1_d0) : (inv ? &prepare_reactivity_h0_d1 : &prepare_reactivity_h0_d0); break;
        case FFX_FSR3UPSCALER_PASS_LUMA_INSTABILITY: blob = hdr ? (inv ? &luma_instability_h1_d1 : &luma_instability_h1_d0) : (inv ? &luma_instability_h0_d1 : &luma_instability_h0_d0); break;
        case FFX_FSR3UPSCALER_PASS_ACCUMULATE: blob = hdr ? (inv ? (lanczos ? &accumulate_h1_d1_l1 : &accumulate_h1_d1_l0) : (lanczos ? &accumulate_h1_d0_l1 : &accumulate_h1_d0_l0)) : (inv ? (lanczos ? &accumulate_h0_d1_l1 : &accumulate_h0_d1_l0) : (lanczos ? &accumulate_h0_d0_l1 : &accumulate_h0_d0_l0)); break;
        case FFX_FSR3UPSCALER_PASS_ACCUMULATE_SHARPEN: blob = hdr ? (inv ? (lanczos ? &accumulate_sharpen_h1_d1_l1 : &accumulate_sharpen_h1_d1_l0) : (lanczos ? &accumulate_sharpen_h1_d0_l1 : &accumulate_sharpen_h1_d0_l0)) : (inv ? (lanczos ? &accumulate_sharpen_h0_d1_l1 : &accumulate_sharpen_h0_d1_l0) : (lanczos ? &accumulate_sharpen_h0_d0_l1 : &accumulate_sharpen_h0_d0_l0)); break;
        case FFX_FSR3UPSCALER_PASS_RCAS: blob = hdr ? (inv ? &rcas_h1_d1 : &rcas_h1_d0) : (inv ? &rcas_h0_d1 : &rcas_h0_d0); break;
        case FFX_FSR3UPSCALER_PASS_DEBUG_VIEW: blob = hdr ? (inv ? &debug_view_h1_d1 : &debug_view_h1_d0) : (inv ? &debug_view_h0_d1 : &debug_view_h0_d0); break;
        case FFX_FSR3UPSCALER_PASS_GENERATE_REACTIVE: blob = hdr ? (inv ? &generate_reactive_h1_d1 : &generate_reactive_h1_d0) : (inv ? &generate_reactive_h0_d1 : &generate_reactive_h0_d0); break;
        default: return FFX_ERROR_INVALID_ARGUMENT;
    }
    if (!blob) return FFX_ERROR_INVALID_ARGUMENT;
    *outBlob = *blob;
    return FFX_OK;
}

extern "C" FfxErrorCode fsr3UpscalerIsWave64(uint32_t, bool& isWave64)
{
    isWave64 = false;
    return FFX_OK;
}
