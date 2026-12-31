// SPDX-License-Identifier: GPL-3.0-or-later
// DLSS Frame Generation through Streamline ([dlss] frame_gen = 1, notes/framegen.md): the game renders and paces as before; Streamline's
// swapchain hooks add one generated frame per presented frame. Reflex and PCL markers (which DLSS-G requires) come from the render thread:
// the whole frame (DLSS evaluation, present) is built there, so one frame index serves the constants, the tags and the markers.
#pragma once
#include <volk.h>

#include <cstdint>

namespace nxrt::extras {

// [dlss] frame_gen: 0 off; 1 (or dlss) DLSS-G (Streamline on Windows, sl-ngx on Linux), which then also loads DLSS-G,
// Reflex and PCL; 2 DLSS-G loaded but kept off (A/B test aid); 3 (or fsr, legacy fsr3/fsr4) FSR frame generation, using FSR 4
// when the GPU/provider offers it and FSR 3 elsewhere; 4 (or dynamic) DLSS-G that runs only below the target frame rate.
// Read at start, and updated live when the F1 menu changes frame_gen (or the developer hot file names it).
int framegen_mode();
bool framegen_requested();   // mode != 0
bool framegen_dlss();        // mode 1, 2 or 4: Streamline is needed
bool framegen_running();     // the chosen backend works (DLSS-G supported, or the FSR swapchain made)
// true when the renderer's present call goes through the FidelityFX replacement swapchain: the queue lock is then taken by
// the FFX submit callbacks, so vk_renderer.cpp must not hold it around vkQueuePresentKHR (deadlock with its present thread).
bool framegen_swapchain_owned();
// Live switch from the F1 menu (or hot file): parse a [dlss] frame_gen word and apply it without a restart when the
// backend is already installed for live use. False when switching backends or when the backend was not loaded at start
// (the word was saved and applies at the next start).
bool framegen_apply_live(const char* word);
bool framegen_live_available();   // at least one frame generation backend is installed for live toggling

struct FramegenTelemetry {
    bool requested = false;   // [dlss] frame_gen != 0
    bool available = false;   // active FG backend is initialized and usable
    bool active = false;      // actively interpolating frames right now
    int mode = 0;             // 0 off, 1 DLSS-G, 2 DLSS-G standby, 3 FSR FG (4 = DLSS-G dynamic)
    double game_fps = 0.0;    // measured game presents/s (~0.5 s window)
    double shown_fps = 0.0;   // measured swapchain presents/s (~0.5 s window)
};
FramegenTelemetry framegen_telemetry();

// The Streamline frame token for DLSS SR's constants (viewport 0). Without frame_gen: a new token per call, as before. With it: the frame
// the render thread is building (its index advances at each present; a second evaluation before the present takes the next index, since
// Streamline refuses two sets of constants in one frame). Null without Streamline.
void* sl_frame_token();

// The frame's depth (r32f) and motion vectors (rg16f, render UV units, previous minus current) of the rendered region, GENERAL layout, in
// the game's orientation (flip_y: the window is presented upside down, so these are flipped for the backbuffer). Render thread, from the
// DLSS evaluation; they are copied, so the caller may reuse its images.
struct FramegenInputs {
    VkImage depth = VK_NULL_HANDLE, motion = VK_NULL_HANDLE;
    VkExtent2D size = {};
    VkExtent2D max_render = {};   // largest scene render size (render quality), 0 = display size
    float jitter_px[2] = {};
    bool reset = false, depth_inverted = true, flip_y = false;
    // Camera of the frame (temporal.cpp's G-buffer block; identity/standards when the game has none). FSR 4 FG requires these.
    float camera_pos[3] = {}, camera_up[3] = {0.0f, 1.0f, 0.0f}, camera_right[3] = {1.0f, 0.0f, 0.0f}, camera_fwd[3] = {0.0f, 0.0f, -1.0f};
    float camera_near = 0.1f, camera_far = 1000.0f, camera_fov_y = 1.0f;
    bool camera_valid = false;
};
void framegen_inputs(void* gfx_device, VkCommandBuffer cb, const FramegenInputs& in);

// The scene without the UI at the backbuffer's size and format (GENERAL layout), drawn as the present draws (nvn_framegen.cpp). Render
// thread, before framegen_present_begin; tagged only when the frame's depth and motion were.
void framegen_hudless(VkCommandBuffer cb, VkImage image, VkImageView view, VkFormat format, VkExtent2D size);

// The present (render thread): before Renderer::end_frame and after it. The picture is the crop (x, y, w, h; empty: all) of a `src` large
// image, letterboxed into the backbuffer with keep_aspect, as the present passes draw it. again: the game's last frame shown once more (no
// new inputs: generation pauses).
// cb: the present's command buffer (still recording).
void framegen_present_begin(VkCommandBuffer cb, VkExtent2D backbuffer, VkExtent2D src, const int32_t crop[4], bool keep_aspect, bool again);
void framegen_present_end();
void framegen_swapchain_reset();   // renderer is idle, before replacing/destroying a swapchain
void framegen_shutdown(void* gfx_device);

// sl.interposer.dll's export `name` (temporal_dlss.cpp); null when Streamline was not started.
void* streamline_proc(const char* name);

#ifndef _WIN32
// Linux DLSS Frame Generation through sl-ngx's presenter (framegen_linux.cpp). The renderer asks whether to use a
// presenter-owned swapchain (offscreen targets, no vkQueuePresentKHR), creates/tears it down with the swapchain, and
// feeds the presenter from end_frame.
bool framegen_presenter_wanted();
bool framegen_presenter_active();
bool framegen_presenter_setup(void* gfx_device, VkSurfaceKHR surface, VkExtent2D extent, VkFormat format, VkColorSpaceKHR color_space);
void framegen_presenter_teardown();
void framegen_presenter_pause();
void framegen_presenter_resume();
bool framegen_presenter_wait_image(VkImage image);   // before overwriting an offscreen target
bool framegen_presenter_next_ready(VkSemaphore* semaphore, uint64_t* value);
bool framegen_presenter_evaluate(VkCommandBuffer cb, VkImage real, VkImageView real_view, VkFormat format, VkExtent2D extent);
void framegen_presenter_handover(VkImage real, VkImageView real_view, VkFormat format, VkExtent2D extent);
#endif

}  // namespace nxrt::extras
