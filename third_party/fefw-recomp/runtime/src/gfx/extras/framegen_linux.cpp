// SPDX-License-Identifier: GPL-3.0-or-later
// Frame generation on Linux: AMD FSR 3 / FSR 4 through the FidelityFX API (framegen_ffx.cpp), and NVIDIA DLSS-G through
// the MIT sl-ngx provider and its presenter (include/sl_ngx/present.h). The DLSS/DLAA upscaler itself lives in
// temporal_dlss_ngx.cpp. The public surface is framegen.h; the Windows build keeps its Streamline + FSR implementation
// in src/gfx/extras/framegen.cpp.
#include "extras/framegen.h"
#include "extras/framegen_ffx.h"
#include "extras/framegen_words.h"
#include "extras/temporal.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "nxrt/config.h"
#include "nxrt/frame_limiter.h"
#include "nxrt/gfx.h"
#include "nxrt/gfx_tuning.h"
#include "nxrt/log.h"
#include "nxrt/platform.h"

#include "../../../third_party/nvidia_streamline/include/sl.h"
#include "../../../third_party/nvidia_streamline/include/sl_consts.h"
#include "../../../third_party/nvidia_streamline/include/sl_pcl.h"
#include "../../../third_party/nvidia_streamline/include/sl_reflex.h"
#include "../../../../../sl-ngx/include/sl_ngx/present.h"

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
bool dlss_fg() {
    const int m = fg_setting();
    return (m == 1 || m == 2 || m == 4) && dlss_ngx_gpu_supported();
}

// ---- dynamic mode (4): generation on only while the game's frame rate is under the target ----
double fg_target_fps() {
    static const double cfg = static_cast<double>(std::clamp<int64_t>(config_get_int("dlss", "frame_gen_target_fps", 0), 0, 1000));
    if (cfg > 0.0) return cfg;
    const double hz = platform::has_window() ? static_cast<double>(platform::display_refresh_hz()) : 0.0;
    return hz > 1.0 ? hz : 60.0;
}
double fg_on_below() {
    static const double v = static_cast<double>(std::clamp<int64_t>(config_get_int("dlss", "frame_gen_on_below_pct", 85), 10, 100)) / 100.0;
    return v;
}
double fg_off_at() {
    static const double v = std::max(fg_on_below(), static_cast<double>(std::clamp<int64_t>(config_get_int("dlss", "frame_gen_off_at_pct", 93), 10, 100)) / 100.0);
    return v;
}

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

struct DlssFns {
    bool tried = false, ok = false;
    PFun_slGetNewFrameToken* token = nullptr;
    PFun_slSetConstants* constants = nullptr;
    PFun_slSetTagForFrame* tag = nullptr;
    PFun_slEvaluateFeature* evaluate = nullptr;
    PFun_slGetFeatureFunction* feature_fn = nullptr;
    PFun_slIsFeatureSupported* supported = nullptr;
    PFun_slReflexSetOptions* reflex_set = nullptr;
    PFun_slReflexSleep* reflex_sleep = nullptr;
    PFun_slReflexGetState* reflex_get = nullptr;
    PFun_slPCLSetMarker* marker = nullptr;
    PFN_slngxPresenterCreate p_create = nullptr;
    PFN_slngxPresent p_present = nullptr;
    PFN_slngxPresenterResize p_resize = nullptr;
    PFN_slngxPresenterPause p_pause = nullptr;
    PFN_slngxPresenterResume p_resume = nullptr;
    PFN_slngxPresenterDestroy p_destroy = nullptr;
    PFN_slngxPresenterGetStats p_stats = nullptr;
    PFN_slngxPresenterPace p_pace = nullptr;
};

struct GenSlot {
    gfx::Image image;
    bool init = false;
};

struct DlssState {
    DlssFns f;
    gfx::Device* dev = nullptr;
    SlngxPresenter* presenter = nullptr;
    VkSemaphore ready = VK_NULL_HANDLE, released = VK_NULL_HANDLE;
    uint64_t ready_next = 0, released_next = 0;
    uint64_t frame_ready_value = 0;
    uint32_t index = 1;
    sl::FrameToken* frame_token = nullptr;
    uint64_t token_index = 0;
    bool open = false, inputs = false;
    Pair pair[2];
    uint32_t cur = 0;
    bool have_bb = false;
    VkExtent2D bb = {};
    int32_t rect[4] = {};
    bool request_gen = false, on = false;
    int streak = 0;
    bool gen_valid = false;
    VkImage gen_image = VK_NULL_HANDLE;
    VkImageView gen_view = VK_NULL_HANDLE;
    VkExtent2D gen_extent = {};
    std::unordered_map<VkImage, GenSlot> gen;
    std::unordered_map<VkImage, uint64_t> in_use;
    std::vector<std::pair<uint32_t, gfx::Image>> retired;
    uint64_t shown0 = 0;
    uint64_t t0 = 0;
    uint32_t n_game = 0, n_on = 0;
    uint64_t hud_t0 = 0, shown_hud0 = 0;
    uint32_t hud_n_game = 0;
    bool dyn_want = false;
    uint32_t dyn_windows = 0, dyn_switches = 0;
    double dyn_target = 0.0;
    uint32_t extra_inputs = 0;
};
DlssState& dst() {
    static DlssState s;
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

bool ensure_image(gfx::Device* dev, gfx::Image& img, std::vector<std::pair<uint32_t, gfx::Image>>* retired, uint32_t index,
                  VkExtent2D e, VkFormat fmt, const char* name) {
    if (img.image && img.extent.width == e.width && img.extent.height == e.height && img.format == fmt) return true;
    if (img.image) {
        if (retired) retired->emplace_back(index, img);
        else if (dev) dev->destroy_image(img);
    }
    img = gfx::Image();
    gfx::ImageDesc d;
    d.format = fmt;
    d.width = e.width;
    d.height = e.height;
    d.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    d.name = name;
    std::string why;
    if (!dev || dev->create_image(d, &img, &why) != VK_SUCCESS) {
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
    if (!ensure_image(s.dev, p.depth, &s.retired, s.index, in.size, VK_FORMAT_R32_SFLOAT, "framegen depth") ||
        !ensure_image(s.dev, p.motion, &s.retired, s.index, in.size, VK_FORMAT_R16G16_SFLOAT, "framegen motion"))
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

Pair* copy_dlss_inputs(DlssState& s, VkCommandBuffer cb, const FramegenInputs& in) {
    Pair& p = s.pair[s.cur];
    s.cur ^= 1u;
    const bool fresh = !p.depth.image || p.depth.extent.width != in.size.width || p.depth.extent.height != in.size.height;
    if (!ensure_image(s.dev, p.depth, &s.retired, s.index, in.size, VK_FORMAT_R32_SFLOAT, "DLSS-G depth") ||
        !ensure_image(s.dev, p.motion, &s.retired, s.index, in.size, VK_FORMAT_R16G16_SFLOAT, "DLSS-G motion"))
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
    const bool film = nxrt::gfx::tuning().film_shown.load(std::memory_order_relaxed);
    const bool live = fsr_fg() && !film;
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

// ---- Linux DLSS Frame Generation (sl-ngx) ---------------------------------------------------------

bool load_dlss_fns() {
    DlssFns& f = dst().f;
    if (f.tried) return f.ok;
    f.tried = true;
    if (!dlss_fg() || !temporal_dlss_started()) return false;
    f.token = reinterpret_cast<PFun_slGetNewFrameToken*>(streamline_proc("slGetNewFrameToken"));
    f.constants = reinterpret_cast<PFun_slSetConstants*>(streamline_proc("slSetConstants"));
    f.tag = reinterpret_cast<PFun_slSetTagForFrame*>(streamline_proc("slSetTagForFrame"));
    f.evaluate = reinterpret_cast<PFun_slEvaluateFeature*>(streamline_proc("slEvaluateFeature"));
    f.feature_fn = reinterpret_cast<PFun_slGetFeatureFunction*>(streamline_proc("slGetFeatureFunction"));
    f.supported = reinterpret_cast<PFun_slIsFeatureSupported*>(streamline_proc("slIsFeatureSupported"));
    f.p_create = reinterpret_cast<PFN_slngxPresenterCreate>(streamline_proc("slngxPresenterCreate"));
    f.p_present = reinterpret_cast<PFN_slngxPresent>(streamline_proc("slngxPresent"));
    f.p_resize = reinterpret_cast<PFN_slngxPresenterResize>(streamline_proc("slngxPresenterResize"));
    f.p_pause = reinterpret_cast<PFN_slngxPresenterPause>(streamline_proc("slngxPresenterPause"));
    f.p_resume = reinterpret_cast<PFN_slngxPresenterResume>(streamline_proc("slngxPresenterResume"));
    f.p_destroy = reinterpret_cast<PFN_slngxPresenterDestroy>(streamline_proc("slngxPresenterDestroy"));
    f.p_stats = reinterpret_cast<PFN_slngxPresenterGetStats>(streamline_proc("slngxPresenterGetStats"));
    f.p_pace = reinterpret_cast<PFN_slngxPresenterPace>(streamline_proc("slngxPresenterPace"));
    if (!f.token || !f.constants || !f.tag || !f.evaluate || !f.feature_fn || !f.p_create || !f.p_present || !f.p_destroy) {
        NXLOG_E(kTag, "the sl-ngx provider lacks the frame generation functions");
        return false;
    }
    auto feature = [&](sl::Feature feat, const char* name, void** out) {
        void* p = nullptr;
        if (f.feature_fn(feat, name, p) != sl::Result::eOk) p = nullptr;
        *out = p;
    };
    f.reflex_set = nullptr;
    f.reflex_sleep = nullptr;
    f.reflex_get = nullptr;
    f.marker = nullptr;
    feature(sl::kFeatureReflex, "slReflexSetOptions", reinterpret_cast<void**>(&f.reflex_set));
    feature(sl::kFeatureReflex, "slReflexSleep", reinterpret_cast<void**>(&f.reflex_sleep));
    feature(sl::kFeatureReflex, "slReflexGetState", reinterpret_cast<void**>(&f.reflex_get));
    feature(sl::kFeaturePCL, "slPCLSetMarker", reinterpret_cast<void**>(&f.marker));
    f.ok = true;
    return true;
}

sl::FrameToken* dlss_token(DlssState& s) {
    if (s.frame_token && s.token_index == s.index) return s.frame_token;
    if (!s.f.token) return nullptr;
    uint32_t idx = static_cast<uint32_t>(s.index);
    sl::FrameToken* t = nullptr;
    if (s.f.token(t, &idx) != sl::Result::eOk || !t) return nullptr;
    s.frame_token = t;
    s.token_index = s.index;
    return t;
}

void dlss_marker(DlssState& s, sl::PCLMarker m) {
    if (!s.f.marker) return;
    if (sl::FrameToken* t = dlss_token(s)) s.f.marker(m, *t);
}

void open_dlss_frame(DlssState& s) {
    if (s.open) return;
    s.open = true;
    sl::FrameToken* t = dlss_token(s);
    if (!t) return;
    if (s.f.reflex_sleep) s.f.reflex_sleep(*t);
    if (s.f.marker) {
        s.f.marker(sl::PCLMarker::eSimulationStart, *t);
        s.f.marker(sl::PCLMarker::eSimulationEnd, *t);
        s.f.marker(sl::PCLMarker::eRenderSubmitStart, *t);
    }
}

sl::Resource sl_resource(VkImage image, VkImageView view, VkFormat format, VkExtent2D extent, VkImageUsageFlags usage) {
    sl::Resource r(sl::ResourceType::eTex2d, reinterpret_cast<void*>(image), nullptr, reinterpret_cast<void*>(view),
                   static_cast<uint32_t>(VK_IMAGE_LAYOUT_GENERAL));
    r.width = extent.width;
    r.height = extent.height;
    r.nativeFormat = static_cast<uint32_t>(format);
    r.mipLevels = 1;
    r.arrayLayers = 1;
    r.usage = usage;
    return r;
}

void destroy_dlss_pairs(DlssState& s) {
    if (s.dev) {
        for (auto& p : s.pair) {
            if (p.depth.image) s.dev->destroy_image(p.depth);
            if (p.motion.image) s.dev->destroy_image(p.motion);
        }
        for (auto& r : s.retired) s.dev->destroy_image(r.second);
    }
    for (auto& p : s.pair) p = Pair();
    s.retired.clear();
}

void destroy_dlss_generated(DlssState& s) {
    if (s.dev) {
        for (auto& kv : s.gen) s.dev->destroy_image(kv.second.image);
    }
    s.gen.clear();
    s.in_use.clear();
}

void teardown_presenter(DlssState& s, bool wait_idle) {
    if (s.presenter && s.f.p_destroy) s.f.p_destroy(s.presenter);
    s.presenter = nullptr;
    if (s.dev) {
        if (wait_idle) s.dev->wait_idle();
        destroy_dlss_generated(s);
        destroy_dlss_pairs(s);
        if (s.ready) { vkDestroySemaphore(s.dev->device(), s.ready, nullptr); s.ready = VK_NULL_HANDLE; }
        if (s.released) { vkDestroySemaphore(s.dev->device(), s.released, nullptr); s.released = VK_NULL_HANDLE; }
    } else {
        destroy_dlss_generated(s);
        destroy_dlss_pairs(s);
    }
    s.dev = nullptr;
    s.ready_next = s.released_next = s.frame_ready_value = 0;
    s.frame_token = nullptr;
    s.token_index = 0;
    s.open = s.inputs = false;
    s.have_bb = false;
    s.bb = {};
    s.request_gen = s.on = false;
    s.streak = 0;
    s.gen_valid = false;
    s.gen_image = VK_NULL_HANDLE;
    s.gen_view = VK_NULL_HANDLE;
    s.gen_extent = {};
    s.shown0 = s.t0 = s.hud_t0 = s.shown_hud0 = 0;
    s.n_game = s.n_on = s.hud_n_game = 0;
    s.dyn_want = false;
    s.dyn_windows = s.dyn_switches = 0;
    s.extra_inputs = 0;
}

bool create_timeline_semaphore(gfx::Device* dev, VkSemaphore* out) {
    VkSemaphoreTypeCreateInfo tci = {VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
    tci.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    tci.initialValue = 0;
    VkSemaphoreCreateInfo ci = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &tci};
    return vkCreateSemaphore(dev->device(), &ci, nullptr, out) == VK_SUCCESS;
}

}  // namespace

int framegen_mode() { return fg_setting(); }
bool framegen_requested() { return fsr_fg() || dlss_fg(); }
bool framegen_dlss() { return dlss_fg(); }
bool framegen_running() {
    if (fsr_fg()) return ffx_fg_swapchain_active();
    return dlss_fg() && dst().presenter != nullptr;
}
bool framegen_swapchain_owned() { return ffx_fg_swapchain_active(); }
bool framegen_live_available() { return ffx_fg_swapchain_active() || dst().presenter != nullptr; }
bool framegen_apply_live(const char* word) {
    bool known = true;
    const int next = framegen_parse_word(word ? word : "", &known);
    if (!known) return false;
    const int cur = fg_setting();
    if (next == cur) return true;
    const bool fsr_ready = ffx_fg_swapchain_active() && (cur == 0 || cur == 3);
    const bool dlss_ready = dst().presenter != nullptr && cur != 3;
    const bool ok = next == 0 || (next == 3 && fsr_ready) || ((next == 1 || next == 2 || next == 4) && dlss_ready);
    if (!ok) {
        NXLOG_I(kTag, "frame generation -> %s saved; it applies at the next start (that backend is not ready live)", word ? word : "");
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
    if (fsr_fg()) {
        if (!ffx_fg_swapchain_active() || !in.depth || !in.motion || !in.size.width || !in.size.height) return;
        State& s = st();
        s.dev = static_cast<gfx::Device*>(gfx_device);
        if (s.inputs) return;
        if (Pair* p = copy_inputs(s, cb, in)) {
            s.ffx = FfxFgFrame();
            s.ffx.depth = p->depth.image;
            s.ffx.motion = p->motion.image;
            s.ffx.render = in.size;
            s.ffx.max_render = in.max_render;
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
        return;
    }
    if (!dlss_fg() || !streamline_framegen_available()) return;
    if (!in.depth || !in.motion || !in.size.width || !in.size.height) return;
    DlssState& s = dst();
    if (!s.presenter) return;
    s.dev = static_cast<gfx::Device*>(gfx_device);
    if (!load_dlss_fns()) return;
    if (s.inputs) {
        ++s.extra_inputs;
        return;
    }
    Pair* p = copy_dlss_inputs(s, cb, in);
    if (!p) return;
    sl::FrameToken* t = dlss_token(s);
    if (!t) return;
    open_dlss_frame(s);
    const int32_t w = static_cast<int32_t>(in.size.width), h = static_cast<int32_t>(in.size.height);
    const float fy = in.flip_y ? -1.0f : 1.0f;
    sl::Constants c{};
    sl::float4x4 id{};
    for (int i = 0; i < 4; ++i) id.row[i] = sl::float4(i == 0, i == 1, i == 2, i == 3);
    c.cameraViewToClip = c.clipToCameraView = c.clipToLensClip = c.clipToPrevClip = c.prevClipToClip = id;
    c.jitterOffset = sl::float2(in.jitter_px[0], in.jitter_px[1] * fy);
    c.mvecScale = sl::float2(1.0f, fy);
    c.cameraPinholeOffset = sl::float2(0.0f, 0.0f);
    c.cameraPos = sl::float3(0.0f, 0.0f, 0.0f);
    c.cameraUp = sl::float3(0.0f, 1.0f, 0.0f);
    c.cameraRight = sl::float3(1.0f, 0.0f, 0.0f);
    c.cameraFwd = sl::float3(0.0f, 0.0f, 1.0f);
    c.cameraNear = 0.1f;
    c.cameraFar = 1000.0f;
    c.cameraFOV = 1.0f;
    c.cameraAspectRatio = static_cast<float>(w) / static_cast<float>(h);
    c.depthInverted = in.depth_inverted ? sl::Boolean::eTrue : sl::Boolean::eFalse;
    c.cameraMotionIncluded = sl::Boolean::eTrue;
    c.motionVectors3D = sl::Boolean::eFalse;
    c.reset = in.reset ? sl::Boolean::eTrue : sl::Boolean::eFalse;
    c.motionVectorsJittered = sl::Boolean::eFalse;
    const sl::ViewportHandle vp(0u);
    if (s.f.constants(c, *t, vp) != sl::Result::eOk) {
        NXLOG_W(kTag, "DLSS-G slSetConstants failed");
        return;
    }
    sl::Resource dep = sl_resource(p->depth.image, p->depth.view, VK_FORMAT_R32_SFLOAT, in.size,
                                   VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    sl::Resource mv = sl_resource(p->motion.image, p->motion.view, VK_FORMAT_R16G16_SFLOAT, in.size,
                                  VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    const sl::Extent ext{0, 0, in.size.width, in.size.height};
    sl::ResourceTag tags[2] = {sl::ResourceTag(&dep, sl::kBufferTypeDepth, sl::ResourceLifecycle::eValidUntilPresent, &ext),
                               sl::ResourceTag(&mv, sl::kBufferTypeMotionVectors, sl::ResourceLifecycle::eValidUntilPresent, &ext)};
    nxrt::gfx::cmd_thread_sync();
    if (s.f.tag(*t, vp, tags, 2, reinterpret_cast<sl::CommandBuffer*>(cb)) != sl::Result::eOk) {
        NXLOG_W(kTag, "DLSS-G slSetTagForFrame (depth/motion) failed");
        return;
    }
    s.inputs = true;
}

void framegen_hudless(VkCommandBuffer cb, VkImage image, VkImageView view, VkFormat format, VkExtent2D size) {
    if (fsr_fg()) {
        State& s = st();
        if (s.inputs) s.ffx_hudless = image;
        return;
    }
    DlssState& s = dst();
    if (!dlss_fg() || !s.presenter || !s.inputs || !image || !view) return;
    if (!load_dlss_fns()) return;
    sl::FrameToken* t = dlss_token(s);
    if (!t) return;
    sl::Resource r = sl_resource(image, view, format, size,
                                 VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    const sl::Extent ext{0, 0, size.width, size.height};
    sl::ResourceTag tag(&r, sl::kBufferTypeHUDLessColor, sl::ResourceLifecycle::eValidUntilPresent, &ext);
    nxrt::gfx::cmd_thread_sync();
    const sl::Result res = s.f.tag(*t, sl::ViewportHandle(0u), &tag, 1, reinterpret_cast<sl::CommandBuffer*>(cb));
    if (res != sl::Result::eOk) {
        static bool told = false;
        if (!told) {
            told = true;
            NXLOG_W(kTag, "DLSS-G HUD-less tag failed (%d)", static_cast<int>(res));
        }
    }
}

bool framegen_presenter_wanted() {
    if (!dlss_fg()) return false;
    if (!streamline_framegen_available()) {
        static bool told = false;
        if (!told) {
            told = true;
            NXLOG_W(kTag, "DLSS Frame Generation requested but the sl-ngx provider is not ready (build it with the launcher or setup dlss): ordinary presentation");
        }
        return false;
    }
    uint32_t fam = 0, idx = 0;
    return dlss_ngx_framegen_queue(&fam, &idx);
}

bool framegen_presenter_active() { return dst().presenter != nullptr; }

bool framegen_presenter_setup(void* gfx_device, VkSurfaceKHR surface, VkExtent2D extent, VkFormat format, VkColorSpaceKHR color_space) {
    DlssState& s = dst();
    if (s.presenter) teardown_presenter(s, true);
    if (!dlss_fg() || !gfx_device || !surface || !extent.width || !extent.height) return false;
    if (!streamline_framegen_available()) return false;
    if (!load_dlss_fns()) return false;
    uint32_t fam = 0, idx = 0;
    if (!dlss_ngx_framegen_queue(&fam, &idx)) return false;
    gfx::Device* dev = static_cast<gfx::Device*>(gfx_device);
    s.dev = dev;
    if (!create_timeline_semaphore(dev, &s.ready) || !create_timeline_semaphore(dev, &s.released)) {
        NXLOG_E(kTag, "DLSS Frame Generation: could not create the presenter timelines");
        teardown_presenter(s, false);
        return false;
    }
    SlngxPresenterDesc desc{};
    desc.version = SLNGX_PRESENTER_VERSION;
    desc.surface = surface;
    desc.queueFamily = fam;
    desc.queueIndex = idx;
    desc.deviceBits = dev->features().low_latency2 ? SLNGX_DEVICE_LOW_LATENCY2 : 0u;
    desc.width = extent.width;
    desc.height = extent.height;
    desc.format = format;
    desc.colorSpace = color_space;
    desc.minImageCount = 0;
    SlngxPresenter* p = nullptr;
    const VkResult r = s.f.p_create(&desc, &p);
    if (r != VK_SUCCESS || !p) {
        NXLOG_E(kTag, "DLSS Frame Generation: slngxPresenterCreate failed (%d): using ordinary presentation", static_cast<int>(r));
        teardown_presenter(s, false);
        return false;
    }
    s.presenter = p;
    if (s.f.reflex_set) {
        sl::ReflexOptions ro{};
        ro.mode = sl::ReflexMode::eLowLatency;
        ro.frameLimitUs = 0;
        const sl::Result rr = s.f.reflex_set(ro);
        if (rr != sl::Result::eOk) NXLOG_W(kTag, "DLSS Frame Generation: slReflexSetOptions failed (%d)", static_cast<int>(rr));
    }
    // The frame numbers go on from the last one the provider gave out. DLSS counts in the same row, and sl-ngx keeps the eight highest
    // numbers of each viewport: starting at 1 again after a rebuild (HDR switched, V-sync, the window) had every new frame thrown out
    // before its evaluation. That turned DLSS off for the session and left nothing generated (#89).
    sl::FrameToken* last = nullptr;
    if (s.f.token(last, nullptr) == sl::Result::eOk && last) s.index = std::max(s.index, static_cast<uint32_t>(*last)) + 1;
    NXLOG_I(kTag, "NVIDIA DLSS Frame Generation ready (%ux%u format %d, sl-ngx presenter on queue %u/%u)", extent.width, extent.height,
            static_cast<int>(format), fam, idx);
    return true;
}

void framegen_presenter_teardown() {
    DlssState& s = dst();
    if (!s.presenter && !s.dev) return;
    teardown_presenter(s, true);
}
void framegen_presenter_pause() {
    DlssState& s = dst();
    if (s.presenter && s.f.p_pause) s.f.p_pause(s.presenter);
}
void framegen_presenter_resume() {
    DlssState& s = dst();
    if (s.presenter && s.f.p_resume) s.f.p_resume(s.presenter);
}

bool framegen_presenter_wait_image(VkImage image) {
    DlssState& s = dst();
    if (!s.presenter || !s.released || !s.dev || !image) return true;
    uint64_t value = 0;
    std::vector<VkImage> keys;
    auto note = [&](VkImage im) {
        auto it = s.in_use.find(im);
        if (it == s.in_use.end()) return;
        value = std::max(value, it->second);
        keys.push_back(im);
    };
    note(image);
    auto git = s.gen.find(image);
    if (git != s.gen.end()) note(git->second.image.image);
    if (!value) return true;
    VkSemaphoreWaitInfo wi = {VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
    wi.semaphoreCount = 1;
    wi.pSemaphores = &s.released;
    wi.pValues = &value;
    const VkResult r = vkWaitSemaphores(s.dev->device(), &wi, 2000000000ull);
    if (r == VK_SUCCESS) {
        for (VkImage k : keys) s.in_use.erase(k);
        return true;
    }
    if (r == VK_TIMEOUT) {
        static uint64_t last = 0;
        const uint64_t now = FrameLimiter::now_ns();
        if (!last || now - last > 1000000000ull) {
            last = now;
            NXLOG_W(kTag, "waiting for the sl-ngx presenter to release a frame");
        }
        return false;
    }
    if (r == VK_ERROR_DEVICE_LOST) s.dev->note_device_lost(r, "framegen_presenter_wait_image");
    return false;
}

bool framegen_presenter_next_ready(VkSemaphore* semaphore, uint64_t* value) {
    DlssState& s = dst();
    if (!s.presenter || !s.ready) return false;
    s.frame_ready_value = ++s.ready_next;
    if (semaphore) *semaphore = s.ready;
    if (value) *value = s.frame_ready_value;
    return true;
}

bool framegen_presenter_evaluate(VkCommandBuffer cb, VkImage real, VkImageView real_view, VkFormat format, VkExtent2D extent) {
    DlssState& s = dst();
    s.gen_valid = false;
    s.gen_image = VK_NULL_HANDLE;
    s.gen_view = VK_NULL_HANDLE;
    s.gen_extent = {};
    if (!s.presenter || !dlss_fg() || !s.request_gen || !s.inputs || !cb || !real || !real_view || !extent.width || !extent.height ||
        nxrt::gfx::tuning().film_shown.load(std::memory_order_relaxed)) return false;
    if (!load_dlss_fns() || !s.dev) return false;
    sl::FrameToken* t = dlss_token(s);
    if (!t) return false;
    auto it = s.gen.find(real);
    if (it != s.gen.end() && it->second.image.image &&
        (it->second.image.extent.width != extent.width || it->second.image.extent.height != extent.height || it->second.image.format != format)) {
        s.dev->destroy_image(it->second.image);
        s.gen.erase(it);
        it = s.gen.end();
    }
    if (it == s.gen.end()) {
        GenSlot slot;
        if (!ensure_image(s.dev, slot.image, nullptr, s.index, extent, format, "DLSS-G generated frame")) return false;
        it = s.gen.emplace(real, slot).first;
    }
    GenSlot& g = it->second;
    VkImageMemoryBarrier2 ib = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    ib.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    ib.srcAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    ib.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    ib.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    ib.oldLayout = g.init ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_UNDEFINED;
    ib.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    ib.srcQueueFamilyIndex = ib.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    ib.image = g.image.image;
    ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    barrier(cb, &ib, 1);
    g.init = true;
    sl::Resource real_res = sl_resource(real, real_view, format, extent,
                                        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                                            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
    sl::Resource out_res = sl_resource(g.image.image, g.image.view, format, extent,
                                       VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    const sl::Extent ext{0, 0, extent.width, extent.height};
    sl::ResourceTag out_tag(&out_res, sl::kBufferTypeScalingOutputColor, sl::ResourceLifecycle::eValidUntilPresent, &ext);
    sl::ResourceTag shown_tag(&real_res, sl::kBufferTypeScalingInputColor, sl::ResourceLifecycle::eValidUntilPresent, &ext);
    sl::ViewportHandle vp(0u);
    const sl::BaseStructure* inputs[] = {&vp, &out_tag, &shown_tag};
    nxrt::gfx::cmd_thread_sync();
    const sl::Result r = s.f.evaluate(sl::kFeatureDLSS_G, *t, inputs, 3, reinterpret_cast<sl::CommandBuffer*>(cb));
    if (r != sl::Result::eOk) {
        static sl::Result last = sl::Result::eOk;
        static uint64_t count = 0;
        if (r != last || count == 0 || count % 600 == 0)
            NXLOG_W(kTag, "DLSS-G evaluate failed (%d) (%llu times): presenting the rendered frame only", static_cast<int>(r), static_cast<unsigned long long>(++count));
        else
            ++count;
        last = r;
        return false;
    }
    barrier(cb, nullptr, 0);
    s.gen_valid = true;
    s.gen_image = g.image.image;
    s.gen_view = g.image.view;
    s.gen_extent = extent;
    return true;
}

void framegen_presenter_handover(VkImage real, VkImageView real_view, VkFormat format, VkExtent2D extent) {
    (void)real_view;
    (void)format;
    DlssState& s = dst();
    if (!s.presenter || !s.f.p_present || !s.ready || !s.released || !real) return;
    SlngxPresentFrame f{};
    f.version = SLNGX_PRESENTER_VERSION;
    f.frame = static_cast<uint32_t>(s.index);
    f.real = {real, VK_IMAGE_LAYOUT_GENERAL, extent.width, extent.height};
    if (s.gen_valid && s.gen_image) f.generated = {s.gen_image, VK_IMAGE_LAYOUT_GENERAL, s.gen_extent.width, s.gen_extent.height};
    f.ready = s.ready;
    f.readyValue = s.frame_ready_value;
    const uint64_t rel_value = ++s.released_next;
    f.released = s.released;
    f.releasedValue = rel_value;
    const VkResult r = s.f.p_present(s.presenter, &f, UINT64_MAX);
    if (r != VK_SUCCESS) {
        static uint64_t last = 0;
        const uint64_t now = FrameLimiter::now_ns();
        if (!last || now - last > 1000000000ull) {
            last = now;
            NXLOG_W(kTag, "slngxPresent failed (%d)", static_cast<int>(r));
        }
        s.gen_valid = false;
        return;
    }
    s.in_use[real] = rel_value;
    if (s.gen_valid && s.gen_image) s.in_use[s.gen_image] = rel_value;
    s.gen_valid = false;
}

void framegen_present_begin(VkCommandBuffer cb, VkExtent2D backbuffer, VkExtent2D src, const int32_t crop[4], bool keep_aspect, bool again) {
    DlssState& d = dst();
    if (d.presenter) {
        d.gen_valid = false;
        d.gen_image = VK_NULL_HANDLE;
        d.gen_view = VK_NULL_HANDLE;
        d.gen_extent = {};
        int32_t rect[4];
        picture_rect(backbuffer, src, crop, keep_aspect, rect);
        const bool moved = !d.have_bb || backbuffer.width != d.bb.width || backbuffer.height != d.bb.height || !std::equal(rect, rect + 4, d.rect);
        d.bb = backbuffer;
        std::copy(rect, rect + 4, d.rect);
        d.have_bb = true;
        if (!dlss_fg() || !load_dlss_fns()) {
            if (d.on) NXLOG_I(kTag, "DLSS frame generation off at frame %llu", static_cast<unsigned long long>(d.index));
            d.on = d.request_gen = false;
            d.streak = 0;
            publish(true, false);
            return;
        }
        const int mode = fg_setting();
        const bool film = nxrt::gfx::tuning().film_shown.load(std::memory_order_relaxed);
        const bool want = d.inputs && !again && !film && (mode == 1 || (mode == 4 && d.dyn_want)) && !moved;
        d.streak = want ? d.streak + 1 : 0;
        const bool on = want && d.streak >= 2;
        if (on != d.on) NXLOG_I(kTag, "DLSS frame generation %s at frame %llu", on ? "on" : "off", static_cast<unsigned long long>(d.index));
        d.on = on;
        d.request_gen = on;
        open_dlss_frame(d);
        if (d.f.marker) {
            dlss_marker(d, sl::PCLMarker::eRenderSubmitEnd);
            dlss_marker(d, sl::PCLMarker::ePresentStart);
        }
        const bool live = mode == 1 || (mode == 4 && d.dyn_want);
        publish(true, d.on || live);
        return;
    }
    if (!ffx_fg_swapchain_active()) return;
    int32_t rect[4];
    picture_rect(backbuffer, src, crop, keep_aspect, rect);
    present_begin(st(), cb, backbuffer, rect, again);
}

void framegen_present_end() {
    DlssState& d = dst();
    if (d.presenter) {
        if (d.f.marker) dlss_marker(d, sl::PCLMarker::ePresentEnd);
        uint64_t shown = 0;
        if (d.f.p_stats && d.presenter) {
            SlngxPresenterStats ps{};
            ps.version = SLNGX_PRESENTER_VERSION;
            if (d.f.p_stats(d.presenter, &ps) == VK_SUCCESS) shown = ps.generatedPresented + ps.realPresented;
        }
        publish(true, d.on);
        const uint64_t now = FrameLimiter::now_ns();
        if (!d.t0 || shown < d.shown0) {
            d.t0 = now;
            d.shown0 = shown;
            d.n_game = d.n_on = 0;
        } else {
            ++d.n_game;
            d.n_on += d.on ? 1 : 0;
            if (now - d.t0 >= 2000000000ull) {
                const double sec = static_cast<double>(now - d.t0) * 1e-9;
                NXLOG_I(kTag, "DLSS-G: %.1f game fps, %.1f shown fps (presenter), generation on %u of %u frames",
                        d.n_game / sec, static_cast<double>(shown - d.shown0) / sec, d.n_on, d.n_game);
                if (fg_setting() == 4)
                    NXLOG_I(kTag, "dynamic: target %.0f fps, generation turns on under %.0f game fps and off at %.0f; now %s, %u switches",
                            d.dyn_target, d.dyn_target * fg_on_below(), d.dyn_target * fg_off_at(), d.dyn_want ? "on" : "off", d.dyn_switches);
                d.dyn_switches = 0;
                if (d.extra_inputs) {
                    NXLOG_W(kTag, "%u frames had more than one DLSS evaluation (frame generation used the first one's inputs)", d.extra_inputs);
                    d.extra_inputs = 0;
                }
                d.t0 = now;
                d.shown0 = shown;
                d.n_game = d.n_on = 0;
            }
        }
        if (!d.hud_t0 || shown < d.shown_hud0) {
            d.hud_t0 = now;
            d.shown_hud0 = shown;
            d.hud_n_game = 0;
        } else {
            ++d.hud_n_game;
            if (now - d.hud_t0 >= 500000000ull) {
                const double sec = static_cast<double>(now - d.hud_t0) * 1e-9;
                TelemetryAtomic& t = tel();
                const double fps = d.hud_n_game / sec;
                t.game_fps.store(fps, std::memory_order_relaxed);
                t.shown_fps.store(static_cast<double>(shown - d.shown_hud0) / sec, std::memory_order_relaxed);
                if (fg_setting() == 4) {
                    d.dyn_target = fg_target_fps();
                    const bool flip = d.dyn_want ? fps >= d.dyn_target * fg_off_at() : fps < d.dyn_target * fg_on_below();
                    d.dyn_windows = flip ? d.dyn_windows + 1 : 0;
                    if (d.dyn_windows >= (d.dyn_want ? 4u : 2u)) {
                        d.dyn_want = !d.dyn_want;
                        d.dyn_windows = 0;
                        ++d.dyn_switches;
                    }
                }
                d.hud_t0 = now;
                d.shown_hud0 = shown;
                d.hud_n_game = 0;
            }
        }
        for (size_t i = 0; i < d.retired.size();) {
            if (d.index - d.retired[i].first > 8) {
                if (d.dev) d.dev->destroy_image(d.retired[i].second);
                d.retired.erase(d.retired.begin() + static_cast<ptrdiff_t>(i));
            } else {
                ++i;
            }
        }
        d.open = false;
        d.inputs = false;
        d.request_gen = false;
        d.gen_valid = false;
        d.frame_token = nullptr;
        d.token_index = 0;
        ++d.index;
        temporal_clear_camera();
        return;
    }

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
    DlssState& d = dst();
    if (d.presenter || d.dev) teardown_presenter(d, true);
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
    DlssState& d = dst();
    if (d.presenter || (d.dev && d.dev == gfx_device)) teardown_presenter(d, true);
    d = DlssState();
    publish(false, false);
    tel().game_fps.store(0.0, std::memory_order_relaxed);
    tel().shown_fps.store(0.0, std::memory_order_relaxed);
}

}  // namespace nxrt::extras
