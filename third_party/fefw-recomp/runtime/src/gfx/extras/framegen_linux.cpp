// SPDX-License-Identifier: GPL-3.0-or-later
// Frame generation on Linux: AMD FSR 3 / FSR 4 through the FidelityFX API (framegen_ffx.cpp). NVIDIA DLSS-G still needs
// its presenter/swapchain integration on Linux (the DLSS/DLAA upscaler itself uses sl-ngx, temporal_dlss_ngx.cpp), so
// DLSS frame-generation choices stay hidden by the launcher and F1 menu there. The public surface is framegen.h; the
// Windows build keeps its Streamline + FSR implementation in src/gfx/extras/framegen.cpp.
#include "extras/framegen.h"
#include "extras/framegen_ffx.h"
#include "extras/framegen_words.h"
#include "extras/temporal.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "nxrt/config.h"
#include "nxrt/frame_limiter.h"
#include "nxrt/gfx.h"
#include "nxrt/log.h"

namespace nxrt::extras {
namespace {

constexpr const char* kTag = "framegen";

std::atomic<int>& fg_mode() {
    static std::atomic<int> v = [] {
        const std::string m = config_get_str("dlss", "frame_gen", "0");
        bool known = true;
        const int mode = framegen_parse_word(m, &known);
        if (!known) NXLOG_W(kTag, "[dlss] frame_gen = %s is not known: off", m.c_str());
        return mode;
    }();
    return v;
}
int fg_setting() { return fg_mode().load(std::memory_order_relaxed); }
bool fsr_fg() { return fg_setting() == 3; }

struct Pair {
    gfx::Image depth, motion;
    bool init = false;
};

struct State {
    gfx::Device* dev = nullptr;
    Pair pair[2];
    uint32_t cur = 0;
    FfxFgFrame ffx;
    VkImage ffx_hudless = VK_NULL_HANDLE;
    bool inputs = false;
    bool on = false;
    int streak = 0;
    uint64_t last_present_ns = 0, count0 = 0;
    uint64_t t0 = 0;
    uint32_t n_game = 0, n_on = 0;
    uint64_t hud_t0 = 0, hud_count0 = 0;
    uint32_t hud_n_game = 0;
    std::vector<std::pair<uint32_t, gfx::Image>> retired;
    uint32_t index = 1;
};
State& st() {
    static State s;
    return s;
}
struct TelemetryAtomic {
    std::atomic<bool> available{false};
    std::atomic<bool> active{false};
    std::atomic<double> game_fps{0.0};
    std::atomic<double> shown_fps{0.0};
};
TelemetryAtomic& tel() {
    static TelemetryAtomic t;
    return t;
}
void publish(bool available, bool active) {
    TelemetryAtomic& t = tel();
    t.available.store(available, std::memory_order_relaxed);
    t.active.store(active, std::memory_order_relaxed);
}

void barrier(VkCommandBuffer cb, const VkImageMemoryBarrier2* imgs, uint32_t n) {
    VkMemoryBarrier2 mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    mb.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    mb.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    mb.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    VkDependencyInfo di = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    di.memoryBarrierCount = 1;
    di.pMemoryBarriers = &mb;
    di.imageMemoryBarrierCount = n;
    di.pImageMemoryBarriers = imgs;
    vkCmdPipelineBarrier2(cb, &di);
}

bool ensure(State& s, gfx::Image& img, VkExtent2D e, VkFormat fmt, const char* name) {
    if (img.image && img.extent.width == e.width && img.extent.height == e.height) return true;
    if (img.image) s.retired.emplace_back(s.index, img);
    img = gfx::Image();
    gfx::ImageDesc d;
    d.format = fmt;
    d.width = e.width;
    d.height = e.height;
    d.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    d.name = name;
    std::string why;
    if (s.dev->create_image(d, &img, &why) != VK_SUCCESS) {
        NXLOG_E(kTag, "%s %ux%u: not made (%s)", name, e.width, e.height, why.c_str());
        img = gfx::Image();
        return false;
    }
    return true;
}

Pair* copy_inputs(State& s, VkCommandBuffer cb, const FramegenInputs& in) {
    Pair& p = s.pair[s.cur];
    s.cur ^= 1u;
    const bool fresh = !p.depth.image || p.depth.extent.width != in.size.width || p.depth.extent.height != in.size.height;
    if (!ensure(s, p.depth, in.size, VK_FORMAT_R32_SFLOAT, "framegen depth") ||
        !ensure(s, p.motion, in.size, VK_FORMAT_R16G16_SFLOAT, "framegen motion"))
        return nullptr;
    if (fresh) p.init = false;
    VkImageMemoryBarrier2 ib[2] = {};
    for (int i = 0; i < 2; ++i) {
        ib[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        ib[i].srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        ib[i].srcAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
        ib[i].dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        ib[i].dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
        ib[i].oldLayout = p.init ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED;
        ib[i].newLayout = VK_IMAGE_LAYOUT_GENERAL;
        ib[i].srcQueueFamilyIndex = ib[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        ib[i].image = i ? p.motion.image : p.depth.image;
        ib[i].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    }
    barrier(cb, ib, 2);
    p.init = true;
    const int32_t w = static_cast<int32_t>(in.size.width), h = static_cast<int32_t>(in.size.height);
    VkImageBlit b = {};
    b.srcSubresource = b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    b.srcOffsets[1] = {w, h, 1};
    b.dstOffsets[0] = {0, in.flip_y ? h : 0, 0};
    b.dstOffsets[1] = {w, in.flip_y ? 0 : h, 1};
    vkCmdBlitImage(cb, in.depth, VK_IMAGE_LAYOUT_GENERAL, p.depth.image, VK_IMAGE_LAYOUT_GENERAL, 1, &b, VK_FILTER_NEAREST);
    vkCmdBlitImage(cb, in.motion, VK_IMAGE_LAYOUT_GENERAL, p.motion.image, VK_IMAGE_LAYOUT_GENERAL, 1, &b, VK_FILTER_NEAREST);
    barrier(cb, nullptr, 0);
    return &p;
}

void picture_rect(VkExtent2D backbuffer, VkExtent2D src, const int32_t crop[4], bool keep_aspect, int32_t rect[4]) {
    double cw = src.width, ch = src.height;
    if (crop && crop[2] > 0 && crop[3] > 0) {
        cw = std::min<double>(crop[2], src.width);
        ch = std::min<double>(crop[3], src.height);
    }
    const double dw = backbuffer.width, dh = backbuffer.height;
    double pw = dw, ph = dh;
    if (keep_aspect && cw > 0 && ch > 0) {
        if (cw / ch > dw / dh) ph = dw * ch / cw;
        else pw = dh * cw / ch;
    }
    rect[0] = static_cast<int32_t>(std::lround((dw - pw) * 0.5));
    rect[1] = static_cast<int32_t>(std::lround((dh - ph) * 0.5));
    rect[2] = static_cast<int32_t>(std::lround(pw));
    rect[3] = static_cast<int32_t>(std::lround(ph));
}

void present_begin(State& s, VkCommandBuffer cb, VkExtent2D backbuffer, const int32_t rect[4], bool again) {
    const uint64_t now = FrameLimiter::now_ns();
    FfxFgFrame f = s.ffx;
    f.frame_ms = s.last_present_ns ? static_cast<float>(std::clamp(static_cast<double>(now - s.last_present_ns) * 1e-6, 1.0, 100.0)) : 16.7f;
    s.last_present_ns = now;
    const bool live = fsr_fg();
    const bool want = live && s.inputs && !again;
    s.streak = want ? s.streak + 1 : 0;
    f.enable = want && s.streak >= 2;
    f.inputs = live && s.inputs;
    f.hudless = live ? s.ffx_hudless : VK_NULL_HANDLE;
    f.bb = backbuffer;
    std::copy(rect, rect + 4, f.rect);
    if (!ffx_fg_frame(cb, f)) {
        publish(false, false);
        return;
    }
    if (f.enable != s.on) NXLOG_I(kTag, "FSR %d frame generation %s at frame %llu", ffx_fg_is_fsr4() ? 4 : 3, f.enable ? "on" : "off",
                                  static_cast<unsigned long long>(s.index));
    s.on = f.enable;
    publish(true, s.on);
}

}  // namespace

int framegen_mode() { return fg_setting(); }
bool framegen_requested() { return fg_setting() != 0; }
bool framegen_dlss() { return false; }   // Streamline/DLSS-G has no Linux runtime
bool framegen_running() { return fsr_fg() && ffx_fg_swapchain_active(); }
bool framegen_swapchain_owned() { return ffx_fg_swapchain_active(); }
bool framegen_live_available() { return ffx_fg_swapchain_active(); }
bool framegen_apply_live(const char* word) {
    bool known = true;
    const int next = framegen_parse_word(word ? word : "", &known);
    if (!known) return false;
    const int cur = fg_setting();
    if (next == cur) return true;
    const bool ok = next == 0 || (next == 3 && ffx_fg_swapchain_active() && (cur == 0 || cur == 3));
    if (!ok) {
        NXLOG_I(kTag, "frame generation -> %s saved; it applies at the next start (not available live)", word ? word : "");
        return false;
    }
    fg_mode().store(next, std::memory_order_relaxed);
    NXLOG_I(kTag, "frame generation -> %s (live)", word ? word : "");
    return true;
}

FramegenTelemetry framegen_telemetry() {
    const TelemetryAtomic& a = tel();
    FramegenTelemetry r;
    r.mode = fg_setting();
    r.requested = r.mode != 0;
    r.available = a.available.load(std::memory_order_relaxed);
    r.active = a.active.load(std::memory_order_relaxed);
    r.game_fps = a.game_fps.load(std::memory_order_relaxed);
    r.shown_fps = a.shown_fps.load(std::memory_order_relaxed);
    return r;
}

void* sl_frame_token() { return nullptr; }

void framegen_inputs(void* gfx_device, VkCommandBuffer cb, const FramegenInputs& in) {
    if (!fsr_fg() || !ffx_fg_swapchain_active()) return;
    State& s = st();
    if (!in.depth || !in.motion || !in.size.width || !in.size.height) return;
    s.dev = static_cast<gfx::Device*>(gfx_device);
    if (s.inputs) return;
    if (Pair* p = copy_inputs(s, cb, in)) {
        s.ffx = FfxFgFrame();
        s.ffx.depth = p->depth.image;
        s.ffx.motion = p->motion.image;
        s.ffx.render = in.size;
        const float fy = in.flip_y ? -1.0f : 1.0f;
        s.ffx.jitter[0] = in.jitter_px[0];
        s.ffx.jitter[1] = in.jitter_px[1] * fy;
        s.ffx.mv_scale[0] = static_cast<float>(in.size.width);
        s.ffx.mv_scale[1] = static_cast<float>(in.size.height) * fy;
        s.ffx.reset = in.reset;
        s.ffx.depth_inverted = in.depth_inverted;
        std::copy(in.camera_pos, in.camera_pos + 3, s.ffx.camera_pos);
        std::copy(in.camera_up, in.camera_up + 3, s.ffx.camera_up);
        std::copy(in.camera_right, in.camera_right + 3, s.ffx.camera_right);
        std::copy(in.camera_fwd, in.camera_fwd + 3, s.ffx.camera_fwd);
        s.ffx.camera_near = in.camera_near;
        s.ffx.camera_far = in.camera_far;
        s.ffx.camera_fov_y = in.camera_fov_y;
        s.ffx.camera_valid = in.camera_valid;
        s.ffx.inputs = true;
        s.inputs = true;
    }
}

void framegen_hudless(VkCommandBuffer, VkImage image, VkImageView, VkFormat, VkExtent2D) {
    if (!fsr_fg()) return;
    State& s = st();
    if (s.inputs) s.ffx_hudless = image;
}

void framegen_present_begin(VkCommandBuffer cb, VkExtent2D backbuffer, VkExtent2D src, const int32_t crop[4], bool keep_aspect, bool again) {
    if (!ffx_fg_swapchain_active()) return;
    int32_t rect[4];
    picture_rect(backbuffer, src, crop, keep_aspect, rect);
    present_begin(st(), cb, backbuffer, rect, again);
}

void framegen_present_end() {
    State& s = st();
    const bool ffx_active = ffx_fg_swapchain_active();
    if (ffx_active && fsr_fg()) {
        const uint64_t now = FrameLimiter::now_ns();
        const uint64_t c = ffx_fg_present_count();
        publish(c > 0 || s.on, s.on);
        if (!s.t0 || c < s.count0) {
            s.t0 = now;
            s.count0 = c;
            s.n_game = s.n_on = 0;
        } else {
            ++s.n_game;
            s.n_on += s.on ? 1 : 0;
            if (now - s.t0 >= 2000000000ull) {
                const double sec = static_cast<double>(now - s.t0) * 1e-9;
                NXLOG_I(kTag, "FSR %d: %.1f game fps, %.1f shown fps (swapchain presents), generation on %u of %u frames", ffx_fg_is_fsr4() ? 4 : 3,
                        s.n_game / sec, static_cast<double>(c - s.count0) / sec, s.n_on, s.n_game);
                s.t0 = now;
                s.count0 = c;
                s.n_game = s.n_on = 0;
            }
        }
        if (!s.hud_t0 || c < s.hud_count0) {
            s.hud_t0 = now;
            s.hud_count0 = c;
            s.hud_n_game = 0;
        } else {
            ++s.hud_n_game;
            if (now - s.hud_t0 >= 500000000ull) {
                const double sec = static_cast<double>(now - s.hud_t0) * 1e-9;
                TelemetryAtomic& t = tel();
                t.game_fps.store(s.hud_n_game / sec, std::memory_order_relaxed);
                t.shown_fps.store(static_cast<double>(c - s.hud_count0) / sec, std::memory_order_relaxed);
                s.hud_t0 = now;
                s.hud_count0 = c;
                s.hud_n_game = 0;
            }
        }
    } else if (ffx_active) {
        publish(true, false);
        s.t0 = s.hud_t0 = s.count0 = s.hud_count0 = 0;
        s.n_game = s.n_on = s.hud_n_game = 0;
    }
    if (!ffx_active && !fsr_fg()) {
        s.inputs = false;
        s.ffx = FfxFgFrame();
        s.ffx_hudless = VK_NULL_HANDLE;
        temporal_clear_camera();
        return;
    }
    for (size_t i = 0; i < s.retired.size();) {
        if (s.index - s.retired[i].first > 8) {
            if (s.dev) s.dev->destroy_image(s.retired[i].second);
            s.retired.erase(s.retired.begin() + static_cast<ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
    ++s.index;
    s.inputs = false;
    s.ffx = FfxFgFrame();
    s.ffx_hudless = VK_NULL_HANDLE;
    temporal_clear_camera();
}

void framegen_swapchain_reset() {
    ffx_fg_swapchain_reset();
    State& s = st();
    s.streak = 0;
    s.inputs = false;
    s.on = false;
    s.ffx = FfxFgFrame();
    s.ffx_hudless = VK_NULL_HANDLE;
    s.t0 = s.hud_t0 = s.count0 = s.hud_count0 = 0;
    s.n_game = s.n_on = s.hud_n_game = 0;
    publish(false, false);
    temporal_clear_camera();
}

void framegen_shutdown(void* gfx_device) {
    ffx_fg_shutdown(gfx_device);
    State& s = st();
    if (s.dev && s.dev == gfx_device) {
        for (auto& p : s.pair) {
            s.dev->destroy_image(p.depth);
            s.dev->destroy_image(p.motion);
        }
        for (auto& p : s.retired) s.dev->destroy_image(p.second);
    }
    s = State();
    publish(false, false);
    tel().game_fps.store(0.0, std::memory_order_relaxed);
    tel().shown_fps.store(0.0, std::memory_order_relaxed);
}

}  // namespace nxrt::extras
