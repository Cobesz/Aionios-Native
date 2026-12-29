# SPDX-License-Identifier: GPL-3.0-or-later
# AMD FidelityFX SDK v2.4.0 provider built from source for Linux (MIT, third_party/amd_ffx_framegen_sdk):
# FSR 3.1 upscaling, FSR 3 frame generation (swapchain + effect, 3.1.7) and the 3.1.7 swapchain/3.x router that FSR 4
# frame generation uses. FSR 4's upscaler and ML effect are loaded separately at run time (fsr4up-vk / fsr4fg-vk, built
# on the player's PC from AMD's SDK DLLs); AMD publishes no Linux Vulkan library. Included by gfx.cmake; linked into
# nxrt_gfx, which exposes no provider symbols (hidden).
set(_ffxfg "${CMAKE_CURRENT_SOURCE_DIR}/third_party/amd_ffx_framegen_sdk")
set(_ffxfg_kits "${_ffxfg}/Kits/FidelityFX")
set(_ffxfg_linux "${_ffxfg}/linux")
file(GLOB _ffxfg_generated CONFIGURE_DEPENDS "${_ffxfg}/generated/fg_blob_*.cpp" "${_ffxfg}/generated/upscaler_blob_*.cpp")
add_library(nxrt_ffx_framegen STATIC
    "${_ffxfg}/generated/fg_blobs.cpp"
    "${_ffxfg}/generated/upscaler_blobs.cpp"
    ${_ffxfg_generated}
    "${_ffxfg_linux}/fg_provider_list.cpp"
    "${_ffxfg_kits}/api/internal/ffx_api.cpp"
    "${_ffxfg_kits}/api/internal/ffx_assert.cpp"
    "${_ffxfg_kits}/api/internal/ffx_message.cpp"
    "${_ffxfg_kits}/api/internal/ffx_object_management.cpp"
    "${_ffxfg_kits}/api/internal/ffx_query_fallback.cpp"
    "${_ffxfg_kits}/backend/vk/ffx_backends_vk.cpp"
    "${_ffxfg_kits}/backend/vk/ffx_vk.cpp"
    "${_ffxfg_kits}/framegeneration/fsr3/internal/ffx_frameinterpolation.cpp"
    "${_ffxfg_kits}/framegeneration/fsr3/internal/ffx_opticalflow.cpp"
    "${_ffxfg_kits}/framegeneration/fsr3/internal/ffx_provider_fsr3framegeneration.cpp"
    "${_ffxfg_kits}/framegeneration/fsr3/vk/ffx_provider_framegenerationswapchain_vk.cpp"
    "${_ffxfg_kits}/framegeneration/fsr3/vk/FrameInterpolationSwapchainVK.cpp"
    "${_ffxfg_kits}/framegeneration/fsr3/vk/FrameInterpolationSwapchainVK_Helpers.cpp"
    "${_ffxfg_kits}/framegeneration/fsr3/vk/FrameInterpolationSwapchainVK_UiComposition.cpp"
    "${_ffxfg_kits}/framegeneration/fsr3/vk/FrameInterpolationSwapchainVK_DebugPacing.cpp"
    "${_ffxfg_kits}/upscalers/fsr3/internal/ffx_fsr3upscaler.cpp"
    "${_ffxfg_kits}/upscalers/fsr3/internal/ffx_provider_fsr3upscale.cpp")
set_target_properties(nxrt_ffx_framegen PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF
    CXX_VISIBILITY_PRESET hidden POSITION_INDEPENDENT_CODE ON)
target_include_directories(nxrt_ffx_framegen SYSTEM PRIVATE
    "${_ffxfg_linux}/win32compat" "${_ffxfg_linux}/miniz" "${_ffxfg_linux}"
    "${_ffxfg_kits}/api/include" "${_ffxfg_kits}/api/internal"
    "${_ffxfg_kits}/backend/vk"
    "${_ffxfg_kits}/framegeneration/include" "${_ffxfg_kits}/framegeneration/include/vk"
    "${_ffxfg_kits}/framegeneration/fsr3/include" "${_ffxfg_kits}/framegeneration/fsr3/include/gpu"
    "${_ffxfg_kits}/framegeneration/fsr3/internal" "${_ffxfg_kits}/framegeneration/fsr3/vk"
    "${_ffxfg_kits}/upscalers/include"
    "${_ffxfg_kits}/upscalers/fsr3/include" "${_ffxfg_kits}/upscalers/fsr3/include/gpu"
    "${_ffxfg_kits}/upscalers/fsr3/internal")
target_compile_definitions(nxrt_ffx_framegen PRIVATE FFX_VK=1 FFX_BACKEND_VK=1 FFX_FRAMEGENERATION=1 FFX_UPSCALER=1
    "FFX_FSR3UPSCALER_CONTEXT_SIZE=(1024*256)")
target_compile_options(nxrt_ffx_framegen PRIVATE -w
    "SHELL:-include ${_ffxfg_linux}/fg_compat.h" "SHELL:-include volk.h")
target_link_libraries(nxrt_ffx_framegen PRIVATE nxrt_volk ZLIB::ZLIB)
