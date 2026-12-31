// SPDX-License-Identifier: GPL-3.0-or-later
// AMD FSR 3 / FSR 4 frame generation through the FidelityFX API 2.4.0 (framegen_ffx.cpp).
// Windows loads amd_fidelityfx_framegeneration_vk.dll (SDK v2.4.0 signed provider: FSR 3 3.1.6, and 4.0.2 on Radeon RX 9000).
// Linux links the FSR 3 provider built from the MIT SDK sources and, for FSR 4, loads the fsr4fg-vk .so built on demand from
// the same AMD SDK DLL. The replacement swapchain is opened by wrapping the Vulkan swapchain functions (volk pointers) once the
// device exists and before the first swapchain is created.
#pragma once
#include <volk.h>

#include <cstdint>

namespace nxrt::gfx {
class Device;
}

namespace nxrt::extras {

// [dlss] frame_gen can use FSR (fsr, or legacy fsr3/fsr4) and a provider is available (read once; before device creation
// for the extra queues). On Linux the provider is built in, so the swapchain hook is installed even while frame_gen is off
// and the F1 menu can toggle generation live; on Windows it is installed when FSR is selected (or off with AMD's DLL there).
bool ffx_fg_wanted();
// Device creation (vk_device.cpp): the queues to add to the graphics family (present, image acquire, async compute; 0 = none),
// then the install once the device and its first queue exist (before any swapchain).
uint32_t ffx_fg_extra_queues(uint32_t family_queue_count);
// family/first: the queue family and first queue index of the three FFX queues (present, acquire, async compute) that
// vk_device.cpp created. They are in the graphics family (first = 1) when it has four queues, else in a second family
// with three queues and present support (first = 0); the game queue stays dev.queue().
void ffx_fg_install(gfx::Device& dev, uint32_t extra_queues, uint32_t family, uint32_t first_queue);

struct FfxFgFrame {
    VkImage depth = VK_NULL_HANDLE, motion = VK_NULL_HANDLE;   // render size, GENERAL, oriented as the backbuffer (framegen.cpp)
    VkExtent2D render = {};
    VkExtent2D max_render = {};                                 // largest scene render size (keeps the effect's render-side resources small)
    float jitter[2] = {}, mv_scale[2] = {};
    bool reset = false, depth_inverted = true, inputs = false, enable = false;
    VkImage hudless = VK_NULL_HANDLE;                           // backbuffer size and format, GENERAL; may be null
    VkExtent2D bb = {};
    int32_t rect[4] = {};
    float frame_ms = 16.7f;
    float camera_pos[3] = {}, camera_up[3] = {0.0f, 1.0f, 0.0f}, camera_right[3] = {1.0f, 0.0f, 0.0f},
          camera_fwd[3] = {0.0f, 0.0f, -1.0f};
    float camera_near = 0.1f, camera_far = 1000.0f, camera_fov_y = 1.0f;
    bool camera_valid = false;
};
// Render thread, before the present (cb: the present's command buffer, recording): configure and, with inputs, the PrepareV2
// dispatch. False: FSR frame generation is not running (no FFX swapchain).
bool ffx_fg_frame(VkCommandBuffer cb, const FfxFgFrame& f);
uint64_t ffx_fg_present_count();   // presents of the FFX swapchain so far (generated ones included)
// True while the renderer's swapchain is the FFX replacement: the present call is made without the device queue lock.
bool ffx_fg_swapchain_active();
// FSR frame generation is chosen and AMD's swapchain will take the place of the renderer's (known from the device setup on). False on Linux
// with frame generation off, although the swapchain is prepared there for the F1 menu's switch.
bool ffx_fg_takes_swapchain();
bool ffx_fg_is_fsr4();             // the selected effect provider is FSR 4 (else FSR 3)
// Renderer is idle before replacing/destroying the swapchain: stop the presenter thread and wait for its GPU work.
void ffx_fg_swapchain_reset();
// Device destruction: drop contexts, swapchain and loaded modules (the Vulkan device must still exist).
void ffx_fg_shutdown(void* gfx_device);

}  // namespace nxrt::extras
