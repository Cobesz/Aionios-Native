// SPDX-License-Identifier: GPL-3.0-or-later
// NVIDIA DLSS Super Resolution / DLAA on Linux through NGX, behind the MIT sl-ngx Streamline-interface provider
// (third_party/sl-ngx). The provider is built on the player's PC from NVIDIA's DLSS SDK and loaded at run time with
// dlopen (no NVIDIA SDK or binary in this repository). sl-ngx is manual-hooking only: there is no interposer, so this
// file feeds NGX through slSetVulkanInfo rather than taking over vkCreateInstance/vkCreateDevice.
#include <dirent.h>
#include <dlfcn.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "extras/framegen.h"
#include "extras/temporal.h"
#include "nxrt/config.h"
#include "nxrt/extras.h"
#include "nxrt/gfx.h"
#include "nxrt/log.h"

#include "../../../third_party/nvidia_streamline/include/sl.h"
#include "../../../third_party/nvidia_streamline/include/sl_consts.h"
#include "../../../third_party/nvidia_streamline/include/sl_dlss.h"
#include "../../../third_party/nvidia_streamline/include/sl_helpers_vk.h"

namespace nxrt::extras {
namespace {

constexpr const char* kTag = "dlss";
constexpr const char* kProviderSo = "libsl_ngx.so";
constexpr const char* kProviderFolder = "upscalers/ngx/";

std::string exe_dir() {
    char buf[PATH_MAX];
    const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return {};
    buf[n] = 0;
    std::string p(buf, static_cast<size_t>(n));
    const size_t s = p.find_last_of('/');
    return s == std::string::npos ? std::string() : p.substr(0, s + 1);
}

bool exists(const std::string& p) {
    struct stat st {};
    return ::stat(p.c_str(), &st) == 0;
}

bool is_dir(const std::string& p) {
    struct stat st {};
    return ::stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool has_ngx_model(const std::string& dir) {
    DIR* d = ::opendir(dir.c_str());
    if (!d) return false;
    bool found = false;
    while (dirent* e = ::readdir(d)) {
        if (std::strncmp(e->d_name, "libnvidia-ngx-dlss.so", 21) == 0) { found = true; break; }
    }
    ::closedir(d);
    return found;
}

// Provider folder: [upscale] dlss_dll (a folder, or the path of libsl_ngx.so / any file in it); unset: the release
// package's upscalers/ngx/ next to the executable when it holds libsl_ngx.so, else the executable's own folder.
std::string sl_dir() {
    std::string p = settings().upscale.dlss_dll;
    if (!p.empty()) {
        if (is_dir(p)) return p.back() == '/' ? p : p + "/";
        const size_t s = p.find_last_of('/');
        return s == std::string::npos ? std::string() : p.substr(0, s + 1);
    }
    const std::string exe = exe_dir();
    const std::string pkg = exe + kProviderFolder;
    return exists(pkg + kProviderSo) ? pkg : exe;
}

struct Sl {
    void* mod = nullptr;
    void* vk_global = nullptr;
    bool tried = false;
    bool nvidia = true;        // allow pre-instance queries until Vulkan selects the adapter
    bool loaded = false;       // sl-ngx loaded and slInit returned eOk
    bool started = false;      // same meaning as the Windows path: provider initialised before the Vulkan instance
    bool device_ready = false; // slSetVulkanInfo with the VkDevice succeeded and NGX started on it
    bool dlssg_supported = false; // slIsFeatureSupported(kFeatureDLSS_G) on the current device
    bool fg_queue_ok = false;     // a second graphics queue was created for the sl-ngx presenter
    uint32_t fg_queue_family = 0, fg_queue_index = 0;
    PFun_slInit* init = nullptr;
    PFun_slIsFeatureSupported* supported = nullptr;
    PFun_slGetNewFrameToken* token = nullptr;
    PFun_slSetConstants* constants = nullptr;
    PFun_slSetTagForFrame* tag = nullptr;
    PFun_slEvaluateFeature* evaluate = nullptr;
    PFun_slGetFeatureFunction* feature_fn = nullptr;
    PFun_slDLSSSetOptions* set_options = nullptr;
    PFun_slDLSSGetOptimalSettings* optimal = nullptr;
    PFun_slFreeResources* free_resources = nullptr;
    PFun_slSetVulkanInfo* set_vulkan_info = nullptr;
    PFun_slGetFeatureRequirements* requirements = nullptr;
    PFun_slShutdown* shutdown = nullptr;
};
Sl& sl_state() {
    static Sl s;
    return s;
}

void on_log(sl::LogType type, const char* msg) {
    std::string m = msg ? msg : "";
    while (!m.empty() && (m.back() == '\n' || m.back() == '\r')) m.pop_back();
    if (type == sl::LogType::eError) NXLOG_E(kTag, "ngx: %s", m.c_str());
    else if (type == sl::LogType::eWarn) NXLOG_W(kTag, "ngx: %s", m.c_str());
    else if (config_get_bool("dlss", "verbose", false)) NXLOG_I(kTag, "ngx: %s", m.c_str());
}

template <class T>
bool load_sym(void* mod, const char* name, T*& out, bool required = true) {
    void* p = ::dlsym(mod, name);
    out = reinterpret_cast<T*>(p);
    if (!p && required) NXLOG_E(kTag, "%s lacks %s", kProviderSo, name);
    return p != nullptr;
}

bool load_provider() {
    Sl& s = sl_state();
    if (s.tried) return s.loaded;
    s.tried = true;
    const std::string dir = sl_dir();
    const std::string so = dir + kProviderSo;
    if (!exists(so)) return false;
    // sl-ngx uses the Vulkan entry points directly; make the loader's symbols visible before dlopen'ing it.
    s.vk_global = ::dlopen("libvulkan.so.1", RTLD_NOW | RTLD_GLOBAL);
    s.mod = ::dlopen(so.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!s.mod) {
        const char* e = ::dlerror();
        NXLOG_E(kTag, "dlopen(%s) failed: %s", so.c_str(), e ? e : "unknown error");
        return false;
    }
    bool ok = true;
    ok &= load_sym(s.mod, "slInit", s.init);
    ok &= load_sym(s.mod, "slIsFeatureSupported", s.supported);
    ok &= load_sym(s.mod, "slGetNewFrameToken", s.token);
    ok &= load_sym(s.mod, "slSetConstants", s.constants);
    ok &= load_sym(s.mod, "slSetTagForFrame", s.tag);
    ok &= load_sym(s.mod, "slEvaluateFeature", s.evaluate);
    ok &= load_sym(s.mod, "slGetFeatureFunction", s.feature_fn);
    ok &= load_sym(s.mod, "slSetVulkanInfo", s.set_vulkan_info);
    ok &= load_sym(s.mod, "slGetFeatureRequirements", s.requirements);
    ok &= load_sym(s.mod, "slFreeResources", s.free_resources, false);
    ok &= load_sym(s.mod, "slShutdown", s.shutdown, false);
    if (!ok) return false;
    static std::wstring plugin_dir;
    plugin_dir.assign(dir.begin(), dir.end());
    static const wchar_t* paths[1];
    paths[0] = plugin_dir.c_str();
    static const sl::Feature features_dlss[] = {sl::kFeatureDLSS};
    static const sl::Feature features_dlss_fg[] = {sl::kFeatureDLSS, sl::kFeatureDLSS_G, sl::kFeatureReflex, sl::kFeaturePCL};
    const bool fg = framegen_dlss();
    sl::Preferences pref;
    pref.showConsole = false;
    pref.logLevel = config_get_bool("dlss", "verbose", false) ? sl::LogLevel::eVerbose : sl::LogLevel::eDefault;
    pref.pathsToPlugins = paths;
    pref.numPathsToPlugins = 1;
    pref.pathToLogsAndData = nullptr;
    pref.logMessageCallback = &on_log;
    pref.flags = sl::PreferenceFlags::eUseManualHooking;
    pref.featuresToLoad = fg ? features_dlss_fg : features_dlss;
    pref.numFeaturesToLoad = fg ? 4 : 1;
    pref.engine = sl::EngineType::eCustom;
    pref.engineVersion = "1.0";
    pref.projectId = "5a1f0c2e-8f3b-4e61-9d4c-7b2e6a90c3d5";
    pref.renderAPI = sl::RenderAPI::eVulkan;
    const sl::Result r = s.init(pref, sl::kSDKVersion);
    if (r != sl::Result::eOk) {
        NXLOG_E(kTag, "slInit failed (%d): DLSS off", static_cast<int>(r));
        return false;
    }
    s.loaded = true;
    s.started = true;
    NXLOG_I(kTag, "NVIDIA NGX DLSS provider %s started from %s", kProviderSo, dir.c_str());
    return true;
}

sl::Resource resource(const TemporalImage& t) {
    sl::Resource r(sl::ResourceType::eTex2d, reinterpret_cast<void*>(t.image), nullptr, reinterpret_cast<void*>(t.view),
                   static_cast<uint32_t>(VK_IMAGE_LAYOUT_GENERAL));
    r.width = t.width;
    r.height = t.height;
    r.nativeFormat = static_cast<uint32_t>(t.format);
    r.mipLevels = 1;
    r.arrayLayers = 1;
    r.flags = 0;
    r.usage = t.usage;
    return r;
}

sl::float4x4 mat(const float* cm) {   // column-major column-vector matrix -> Streamline's row-major row-vector matrix (the same 16 floats)
    sl::float4x4 m;
    for (int i = 0; i < 4; ++i) m.row[i] = sl::float4(cm[i * 4 + 0], cm[i * 4 + 1], cm[i * 4 + 2], cm[i * 4 + 3]);
    return m;
}

// [dlss] preset: default | J | K (any mode) | L | M (Performance / Ultra Performance only). Switchable live.
std::atomic<int> g_dlss_preset{-1};
std::atomic<uint32_t> g_dlss_preset_epoch{0};
int parse_dlss_preset(std::string v) {
    for (char& c : v) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (v.size() == 1 && v[0] >= 'J' && v[0] <= 'M') return static_cast<int>(sl::DLSSPreset::ePresetJ) + (v[0] - 'J');
    return static_cast<int>(sl::DLSSPreset::eDefault);
}
sl::DLSSPreset dlss_preset_now() {
    int p = g_dlss_preset.load(std::memory_order_acquire);
    if (p < 0) {
        p = parse_dlss_preset(config_get_str("dlss", "preset", "default"));
        int expect = -1;
        g_dlss_preset.compare_exchange_strong(expect, p);
        p = g_dlss_preset.load(std::memory_order_acquire);
    }
    return static_cast<sl::DLSSPreset>(p);
}
const char* dlss_preset_label(sl::DLSSPreset p) {
    switch (p) {
        case sl::DLSSPreset::ePresetJ: return "J";
        case sl::DLSSPreset::ePresetK: return "K";
        case sl::DLSSPreset::ePresetL: return "L";
        case sl::DLSSPreset::ePresetM: return "M";
        default: return "default";
    }
}
std::string dlss_preset_in_mode(sl::DLSSMode m) {
    const sl::DLSSPreset p = dlss_preset_now();
    const bool lm = p == sl::DLSSPreset::ePresetL || p == sl::DLSSPreset::ePresetM;
    if (lm && m != sl::DLSSMode::eMaxPerformance && m != sl::DLSSMode::eUltraPerformance)
        return std::string("default (") + dlss_preset_label(p) + " is for Performance / Ultra Performance only)";
    return dlss_preset_label(p);
}

class Dlss final : public TemporalBackend {
public:
    explicit Dlss(gfx::Device& dev) : dev_(&dev) {}
    const char* name() const override { return dlaa_ ? "DLAA" : "DLSS"; }
    void set_dlaa(bool on) { dlaa_ = on; }

    bool evaluate(VkCommandBuffer cb, const TemporalFrame& f) override {
        Sl& s = sl_state();
        if (failed_) return false;
        sl::FrameToken* frame = nullptr;
        if (s.token(frame, nullptr) != sl::Result::eOk || !frame) return fail("slGetNewFrameToken");
        // The mode: kept while the input size stays in its dynamic range (the game may change its render size per frame), else the one
        // whose scale is nearest the actual ratio and whose range holds the input (DLAA at the same size).
        const bool same_out = f.out.width == last_out_.width && f.out.height == last_out_.height;
        ++evals_;
        free_retired(s);
        const uint32_t epoch = g_dlss_preset_epoch.load(std::memory_order_acquire);
        if (!same_out || epoch != preset_epoch_) retire_networks();
        if (epoch != preset_epoch_ && last_mode_ != sl::DLSSMode::eCount && same_out && in_range(range_, f.render))   // [dlss] preset changed live
            NXLOG_I(kTag, "%s: model preset %s (mode %s)", name(), dlss_preset_in_mode(last_mode_).c_str(), mode_name(last_mode_));
        preset_epoch_ = epoch;
        // Quality can accept native dimensions too. Return to DLAA after a sustained
        // native stretch, without changing the network (its history starts again) on transient dynamic-size spikes.
        const bool native = f.render.width == f.out.width && f.render.height == f.out.height;
        constexpr float kRestoreMs = 1500.0f;
        native_ms_ = native && same_out ? std::min(native_ms_ + f.frame_ms, kRestoreMs) : 0.0f;
        const bool restore_dlaa = native_ms_ >= kRestoreMs && last_mode_ != sl::DLSSMode::eDLAA;
        if (!same_out || !in_range(range_, f.render) || restore_dlaa) {
            sl::DLSSMode m = sl::DLSSMode::eDLAA;
            Range rg{f.out.width, f.out.height, f.out.width, f.out.height};
            const double r = static_cast<double>(f.out.width) / static_cast<double>(f.render.width);
            if (!dlaa_ && r >= 1.01) {
                static constexpr struct { sl::DLSSMode m; double scale; } kModes[] = {
                    {sl::DLSSMode::eUltraQuality, 1.3}, {sl::DLSSMode::eMaxQuality, 1.5}, {sl::DLSSMode::eBalanced, 1.0 / 0.58},
                    {sl::DLSSMode::eMaxPerformance, 2.0}, {sl::DLSSMode::eUltraPerformance, 3.0}};
                double best = 1e9;
                bool best_holds = false;
                for (const auto& k : kModes) {
                    Range kr;
                    if (!range_for(s, k.m, f.out, &kr)) continue;
                    const bool holds = in_range(kr, f.render);
                    const double d = std::fabs(std::log(r / k.scale));
                    if ((holds && !best_holds) || (holds == best_holds && d < best)) {
                        best = d;
                        best_holds = holds;
                        m = k.m;
                        rg = kr;
                    }
                }
            }
            if (m != last_mode_ || !same_out)
                NXLOG_I(kTag, "%s: mode %s, %ux%u -> %ux%u (input range %ux%u .. %ux%u), model preset %s", name(), mode_name(m), f.render.width,
                        f.render.height, f.out.width, f.out.height, rg.min_w, rg.min_h, rg.max_w, rg.max_h, dlss_preset_in_mode(m).c_str());
            if (!in_range(rg, f.render) && !same_out)
                NXLOG_W(kTag, "%s: input %ux%u is outside every mode's range for %ux%u", name(), f.render.width, f.render.height, f.out.width, f.out.height);
            last_mode_ = m;
            last_out_ = f.out;
            range_ = rg;
        }
        const Network* net = network_for(s, last_mode_, f.out);
        if (!net) return fail("slDLSSSetOptions");
        const bool other_net = net->vp != last_vp_;   // what it remembers is from before the change of mode
        last_vp_ = net->vp;
        const sl::ViewportHandle vp(net->vp);
        sl::Constants c;
        c.cameraViewToClip = mat(f.view_to_clip);
        c.clipToCameraView = mat(f.clip_to_view);
        c.clipToLensClip = mat(kIdentity);
        c.clipToPrevClip = mat(f.clip_to_prev_clip);
        c.prevClipToClip = mat(f.prev_clip_to_clip);
        c.jitterOffset = sl::float2(f.jitter_px[0], f.jitter_px[1]);
        c.mvecScale = sl::float2(1.0f, 1.0f);   // the motion vectors are already in UV units ([-1, 1] of the render size)
        c.cameraPinholeOffset = sl::float2(0.0f, 0.0f);
        c.cameraPos = sl::float3(f.cam_pos[0], f.cam_pos[1], f.cam_pos[2]);
        c.cameraUp = sl::float3(f.cam_up[0], f.cam_up[1], f.cam_up[2]);
        c.cameraRight = sl::float3(f.cam_right[0], f.cam_right[1], f.cam_right[2]);
        c.cameraFwd = sl::float3(f.cam_fwd[0], f.cam_fwd[1], f.cam_fwd[2]);
        c.cameraNear = f.near_z;
        c.cameraFar = f.far_z;
        c.cameraFOV = f.fov_y;
        c.cameraAspectRatio = f.aspect;
        c.depthInverted = f.depth_inverted ? sl::Boolean::eTrue : sl::Boolean::eFalse;
        c.cameraMotionIncluded = sl::Boolean::eTrue;
        c.motionVectors3D = sl::Boolean::eFalse;
        c.reset = (f.reset || restore_dlaa || other_net) ? sl::Boolean::eTrue : sl::Boolean::eFalse;
        c.motionVectorsJittered = sl::Boolean::eFalse;
        if (s.constants(c, *frame, vp) != sl::Result::eOk) return fail("slSetConstants");
        sl::Resource col = resource(f.color), dep = resource(f.depth), mv = resource(f.motion), out = resource(f.output);
        const sl::Extent in_ext{0, 0, f.render.width, f.render.height}, out_ext{0, 0, f.out.width, f.out.height};
        sl::ResourceTag tags[4] = {sl::ResourceTag(&col, sl::kBufferTypeScalingInputColor, sl::ResourceLifecycle::eValidUntilPresent, &in_ext),
                                   sl::ResourceTag(&dep, sl::kBufferTypeDepth, sl::ResourceLifecycle::eValidUntilPresent, &in_ext),
                                   sl::ResourceTag(&mv, sl::kBufferTypeMotionVectors, sl::ResourceLifecycle::eValidUntilPresent, &in_ext),
                                   sl::ResourceTag(&out, sl::kBufferTypeScalingOutputColor, sl::ResourceLifecycle::eValidUntilPresent, &out_ext)};
        auto* slcb = reinterpret_cast<sl::CommandBuffer*>(cb);
        nxrt::gfx::cmd_thread_sync();   // Streamline records into the command buffer itself
        if (s.tag(*frame, vp, tags, 4, slcb) != sl::Result::eOk) return fail("slSetTagForFrame");
        const sl::BaseStructure* inputs[] = {&vp};
        const sl::Result er = s.evaluate(sl::kFeatureDLSS, *frame, inputs, 1, slcb);
        // eWarnOutOfVRAM (39) is Streamline's warning that the process is over the card's video memory budget, not a failure: it
        // came on a 6 GB RTX 3060 Laptop after 35 minutes and used to turn DLSS off until the game restarted (issue #1).
        if (er == sl::Result::eWarnOutOfVRAM) {
            const uint64_t n = ++vram_warnings_;
            if (n == 1 || n % 3600 == 0)
                NXLOG_W(kTag, "slEvaluateFeature: over the video memory budget (Streamline warning %d, %llu times so far): DLSS stays on",
                        static_cast<int>(er), static_cast<unsigned long long>(n));
            return true;
        }
        if (er != sl::Result::eOk) return fail("slEvaluateFeature", static_cast<int>(er));
        return true;
    }

    // An input no mode takes: NGX refuses the frame (0xbad00005) while Streamline's evaluate still answers ok, so the last good picture
    // stays up. XC3's dynamic resolution fell to 1114x627 under a 1440p output whose modes start at 1280x720. Answers the smallest input
    // some mode takes that is not below `in`.
    VkExtent2D min_input(VkExtent2D out, VkExtent2D in) override {
        if (dlaa_) return {0, 0};
        if (out.width != ranges_out_.width || out.height != ranges_out_.height) {
            ranges_out_ = out;
            ranges_.clear();
            for (sl::DLSSMode m : {sl::DLSSMode::eMaxQuality, sl::DLSSMode::eBalanced, sl::DLSSMode::eMaxPerformance, sl::DLSSMode::eUltraPerformance}) {
                Range r;
                if (!range_for(sl_state(), m, out, &r) || !r.min_w || !r.min_h) continue;
                ranges_.push_back(r);
                NXLOG_I(kTag, "%s: mode %s takes %ux%u .. %ux%u for a %ux%u output", name(), mode_name(m), r.min_w, r.min_h, r.max_w, r.max_h, out.width,
                        out.height);
            }
        }
        VkExtent2D best{0, 0};
        for (const Range& r : ranges_) {
            if (in_range(r, in)) return {0, 0};
            if (r.min_w >= in.width && r.min_h >= in.height && (!best.width || r.min_w < best.width)) best = {r.min_w, r.min_h};
        }
        return best;
    }

private:
    struct Range {
        uint32_t min_w = 0, min_h = 0, max_w = 0, max_h = 0;
    };
    // One network a mode, each on a Streamline viewport of its own. Changing the mode of a viewport builds its network again, which costs a
    // frame of about 35 ms, and the video memory of the old one does not come back (319 MiB at a 4K output, measured with nvngx_dlss
    // 310: XC3 changes its scene size with the card's load, so a session went over a 16 GB card's memory within minutes, issue #23).
    struct Network {
        sl::DLSSMode mode;
        uint32_t vp;
    };
    struct Retired {
        uint32_t vp;
        uint64_t at;   // evals_ when it was last in use
    };
    const Network* network_for(Sl& s, sl::DLSSMode m, VkExtent2D out) {
        for (const Network& n : nets_)
            if (n.mode == m) return &n;
        const Network n{m, next_vp_++};
        if (s.set_options(sl::ViewportHandle(n.vp), options(m, out)) != sl::Result::eOk) return nullptr;
        nets_.push_back(n);
        return &nets_.back();
    }
    void retire_networks() {   // another output size or model preset: none of them fits any more
        for (const Network& n : nets_) retired_.push_back({n.vp, evals_});
        nets_.clear();
        last_vp_ = 0;
    }
    void free_retired(Sl& s) {
        constexpr uint64_t kFramesInFlight = 16;   // more than the replay ever has: the card is done with it
        while (!retired_.empty() && evals_ - retired_.front().at >= kFramesInFlight) {
            const uint32_t vp = retired_.front().vp;
            retired_.erase(retired_.begin());
            if (!s.free_resources) continue;
            nxrt::gfx::cmd_thread_sync();
            const sl::Result r = s.free_resources(sl::kFeatureDLSS, sl::ViewportHandle(vp));
            if (r != sl::Result::eOk) NXLOG_W(kTag, "slFreeResources failed (%d)", static_cast<int>(r));
        }
    }
    static bool in_range(const Range& r, VkExtent2D e) {
        return e.width >= r.min_w && e.height >= r.min_h && e.width <= r.max_w && e.height <= r.max_h && r.max_w;
    }
    static sl::DLSSOptions options(sl::DLSSMode m, VkExtent2D out) {
        sl::DLSSOptions o;
        o.mode = m;
        o.outputWidth = out.width;
        o.outputHeight = out.height;
        o.colorBuffersHDR = sl::Boolean::eTrue;
        o.useAutoExposure = sl::Boolean::eTrue;
        // J and K go to every mode. L and M are the Ultra Performance / Performance models: on DLAA at 4K they drew rows of black lines
        // across the picture and cost frame time (2026-11-22, RTX 5090), so they apply to those two modes only and the rest keep default.
        const sl::DLSSPreset p = dlss_preset_now();
        if (p == sl::DLSSPreset::ePresetL || p == sl::DLSSPreset::ePresetM) o.performancePreset = o.ultraPerformancePreset = p;
        else o.dlaaPreset = o.qualityPreset = o.balancedPreset = o.performancePreset = o.ultraPerformancePreset = o.ultraQualityPreset = p;
        return o;
    }
    static bool range_for(Sl& s, sl::DLSSMode m, VkExtent2D out, Range* r) {
        sl::DLSSOptimalSettings os;
        if (!s.optimal || s.optimal(options(m, out), os) != sl::Result::eOk || !os.optimalRenderWidth) return false;
        r->min_w = os.renderWidthMin ? os.renderWidthMin : os.optimalRenderWidth;
        r->min_h = os.renderHeightMin ? os.renderHeightMin : os.optimalRenderHeight;
        r->max_w = os.renderWidthMax ? os.renderWidthMax : os.optimalRenderWidth;
        r->max_h = os.renderHeightMax ? os.renderHeightMax : os.optimalRenderHeight;
        return true;
    }
    static const char* mode_name(sl::DLSSMode m) {
        switch (m) {
            case sl::DLSSMode::eMaxPerformance: return "Performance";
            case sl::DLSSMode::eBalanced: return "Balanced";
            case sl::DLSSMode::eMaxQuality: return "Quality";
            case sl::DLSSMode::eUltraPerformance: return "Ultra Performance";
            case sl::DLSSMode::eUltraQuality: return "Ultra Quality";
            case sl::DLSSMode::eDLAA: return "DLAA";
            default: return "?";
        }
    }
    static constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    bool fail(const char* what, int code = -1) {
        NXLOG_E(kTag, "%s failed (%d): DLSS off", what, code);
        failed_ = true;
        return false;
    }
    gfx::Device* dev_;
    bool dlaa_ = false, failed_ = false;
    uint64_t vram_warnings_ = 0;
    sl::DLSSMode last_mode_ = sl::DLSSMode::eCount;
    float native_ms_ = 0.0f;
    std::vector<Network> nets_;
    std::vector<Retired> retired_;
    uint32_t next_vp_ = 1;   // DLSS-G takes viewport 0
    uint32_t last_vp_ = 0;   // 0: none yet
    uint64_t evals_ = 0;
    uint32_t preset_epoch_ = 0;
    VkExtent2D last_out_ = {};
    VkExtent2D ranges_out_ = {};
    std::vector<Range> ranges_;
    Range range_;
};

}  // namespace

void set_dlss_preset_live(const char* preset) {
    const int p = parse_dlss_preset(preset ? preset : "default");
    if (g_dlss_preset.exchange(p, std::memory_order_acq_rel) == p) return;
    g_dlss_preset_epoch.fetch_add(1, std::memory_order_acq_rel);
    NXLOG_I(kTag, "DLSS model preset -> %s (live)", dlss_preset_label(static_cast<sl::DLSSPreset>(p)));
}
std::string dlss_preset_current() { return dlss_preset_label(dlss_preset_now()); }

bool temporal_dlss_available() {
    if (!dlss_ngx_gpu_supported()) return false;
    const std::string dir = sl_dir();
    return exists(dir + kProviderSo) && has_ngx_model(dir);
}
bool temporal_dlss_started() { return sl_state().device_ready; }

void* streamline_proc(const char* name) {
    Sl& s = sl_state();
    return s.started && s.mod && name ? ::dlsym(s.mod, name) : nullptr;
}

// No interposer on Linux: sl-ngx is manual-hooking only and the runtime creates its own Vulkan instance/device. Keep
// the function for the shared vk_device.cpp call site (it returns null so volk uses the normal loader).
bool dlss_startup_wanted() {
    const UpscaleMode m = settings().upscale.mode;
    if (m == UpscaleMode::Dlss || m == UpscaleMode::Dlaa) return true;
    std::string u = config_get_str("dlss", "upscaler", "taau");
    for (char& c : u) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return u == "dlss" || (u == "auto" && temporal_dlss_available()) || framegen_dlss();
}

PFN_vkGetInstanceProcAddr streamline_preinit() {
    // Linux uses the normal loader. Query provider extensions once volk is ready.
    return nullptr;
}

// NGX can request instance extensions, so a device-only check would still load sl-ngx on AMD.
// Only probe when DLSS is requested. On uncertain enumeration retain the provider's normal query.
// Look up the temporary instance's entry points without replacing the process-wide volk table.
static bool may_have_nvidia() {
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ci = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo = &app;
    VkInstance inst = VK_NULL_HANDLE;
    if (vkCreateInstance(&ci, nullptr, &inst) != VK_SUCCESS) return true;
    auto enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(vkGetInstanceProcAddr(inst, "vkEnumeratePhysicalDevices"));
    auto properties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(vkGetInstanceProcAddr(inst, "vkGetPhysicalDeviceProperties"));
    auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(vkGetInstanceProcAddr(inst, "vkDestroyInstance"));
    bool possible = true;
    uint32_t n = 0;
    if (enumerate && properties && enumerate(inst, &n, nullptr) == VK_SUCCESS && n) {
        std::vector<VkPhysicalDevice> devices(n);
        if (enumerate(inst, &n, devices.data()) == VK_SUCCESS && n) {
            possible = false;
            for (uint32_t i = 0; i < n; ++i) {
                VkPhysicalDeviceProperties props{};
                properties(devices[i], &props);
                if (props.vendorID == 0x10de) { possible = true; break; }
            }
        }
    }
    destroy(inst, nullptr);
    return possible;
}

bool dlss_ngx_instance_extensions(std::vector<const char*>& out) {
    if (!dlss_startup_wanted() || !exists(sl_dir() + kProviderSo) || !may_have_nvidia()) return false;
    Sl& s = sl_state();
    if (!load_provider()) return false;
    bool any = false;
    const sl::Feature feats[] = {sl::kFeatureDLSS, sl::kFeatureDLSS_G};
    for (sl::Feature f : feats) {
        if (f == sl::kFeatureDLSS_G && !framegen_dlss()) continue;
        sl::FeatureRequirements req{};
        const sl::Result r = s.requirements(f, req);
        if (r != sl::Result::eOk) {
            NXLOG_W(kTag, "slGetFeatureRequirements(%d) failed (%d)", static_cast<int>(f), static_cast<int>(r));
            continue;
        }
        any = true;
        for (uint32_t i = 0; i < req.vkNumInstanceExtensions; ++i) {
            const char* e = req.vkInstanceExtensions ? req.vkInstanceExtensions[i] : nullptr;
            if (!e || !*e) continue;
            if (std::find(out.begin(), out.end(), e) == out.end()) out.push_back(e);
        }
    }
    return any;
}

bool dlss_ngx_device_extensions(VkInstance instance, VkPhysicalDevice physical, std::vector<const char*>& out) {
    Sl& s = sl_state();
    if (!s.loaded || !s.set_vulkan_info || !s.requirements) return false;
    sl::VulkanInfo info{};
    info.instance = instance;
    info.physicalDevice = physical;
    sl::Result r = s.set_vulkan_info(info);
    if (r != sl::Result::eOk) {
        NXLOG_W(kTag, "slSetVulkanInfo(instance/physical) failed (%d)", static_cast<int>(r));
        return false;
    }
    bool any = false;
    const sl::Feature feats[] = {sl::kFeatureDLSS, sl::kFeatureDLSS_G};
    for (sl::Feature f : feats) {
        if (f == sl::kFeatureDLSS_G && !framegen_dlss()) continue;
        sl::FeatureRequirements req{};
        r = s.requirements(f, req);
        if (r != sl::Result::eOk) {
            NXLOG_W(kTag, "slGetFeatureRequirements(%d device) failed (%d)", static_cast<int>(f), static_cast<int>(r));
            continue;
        }
        any = true;
        for (uint32_t i = 0; i < req.vkNumDeviceExtensions; ++i) {
            const char* e = req.vkDeviceExtensions ? req.vkDeviceExtensions[i] : nullptr;
            if (!e || !*e) continue;
            if (std::find(out.begin(), out.end(), e) == out.end()) out.push_back(e);
        }
    }
    return any;
}

bool dlss_ngx_device_created(VkInstance instance, VkPhysicalDevice physical, VkDevice device, uint32_t queue_family, uint32_t queue_index,
                             uint32_t fg_queue_index) {
    Sl& s = sl_state();
    if (!s.loaded || !s.set_vulkan_info) return false;
    sl::VulkanInfo info{};
    info.instance = instance;
    info.physicalDevice = physical;
    info.device = device;
    info.graphicsQueueFamily = queue_family;
    info.graphicsQueueIndex = queue_index;
    info.computeQueueFamily = queue_family;
    info.computeQueueIndex = queue_index;
    const sl::Result r = s.set_vulkan_info(info);
    if (r != sl::Result::eOk) {
        NXLOG_W(kTag, "slSetVulkanInfo(device) failed (%d): DLSS off", static_cast<int>(r));
        s.started = false;
        return false;
    }
    s.device_ready = true;
    s.fg_queue_ok = fg_queue_index != UINT32_MAX;
    s.fg_queue_family = queue_family;
    s.fg_queue_index = fg_queue_index;
    NXLOG_I(kTag, "NVIDIA NGX started on the Vulkan device");
    if (framegen_dlss()) {
        if (!s.fg_queue_ok) {
            NXLOG_W(kTag, "DLSS Frame Generation needs a second graphics queue in family %u for its presenter: ordinary presentation", queue_family);
            return true;
        }
        sl::AdapterInfo ai;
        ai.vkPhysicalDevice = reinterpret_cast<void*>(physical);
        const sl::Result sup = s.supported(sl::kFeatureDLSS_G, ai);
        if (sup == sl::Result::eOk) {
            s.dlssg_supported = true;
            NXLOG_I(kTag, "NVIDIA NGX DLSS Frame Generation available through sl-ngx");
        } else {
            NXLOG_W(kTag, "DLSS Frame Generation is not supported here (slIsFeatureSupported %d): ordinary presentation", static_cast<int>(sup));
        }
    }
    return true;
}

bool dlss_ngx_framegen_queue(uint32_t* family, uint32_t* index) {
    Sl& s = sl_state();
    if (!s.loaded || !s.device_ready || !s.dlssg_supported || !s.fg_queue_ok) return false;
    if (family) *family = s.fg_queue_family;
    if (index) *index = s.fg_queue_index;
    return true;
}

bool streamline_framegen_available() {
    Sl& s = sl_state();
    return framegen_dlss() && s.started && s.device_ready && s.dlssg_supported && s.fg_queue_ok;
}
bool dlss_ngx_gpu_supported() { return sl_state().nvidia; }

void streamline_check_framegen(VkPhysicalDevice physical) {
    // Hybrid systems can enumerate NVIDIA and still select an integrated GPU.
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(physical, &props);
    if (props.vendorID != 0x10de && dlss_startup_wanted())
        NXLOG_I(kTag, "Selected GPU is not NVIDIA: skipping NGX and DLSS Frame Generation");
    sl_state().nvidia = props.vendorID == 0x10de;
}

void streamline_shutdown() {
    Sl& s = sl_state();
    if (!s.loaded) return;
    if (s.shutdown) {
        const sl::Result r = s.shutdown();
        if (r != sl::Result::eOk) NXLOG_W(kTag, "slShutdown failed (%d)", static_cast<int>(r));
    }
    s.started = s.device_ready = s.dlssg_supported = s.fg_queue_ok = false;
    s.loaded = false;
    s.tried = true;
}

TemporalBackend* temporal_dlss(void* gfx_device, bool dlaa) {
    if (!dlss_ngx_gpu_supported()) return nullptr;
    static Dlss* inst = nullptr;
    static bool tried = false;
    Sl& s = sl_state();
    if (!tried && gfx_device) {
        tried = true;
        if (!s.loaded || !s.device_ready) {
            NXLOG_W(kTag, "DLSS needs the Linux NGX provider: choose DLSS in the launcher so it prepares %s next to the game executable (or name its folder in [upscale] dlss_dll)",
                    kProviderSo);
            return nullptr;
        }
        gfx::Device& dev = *static_cast<gfx::Device*>(gfx_device);
        sl::AdapterInfo ai;
        ai.vkPhysicalDevice = reinterpret_cast<void*>(dev.physical());
        const sl::Result sup = s.supported(sl::kFeatureDLSS, ai);
        if (sup != sl::Result::eOk) {
            NXLOG_W(kTag, "DLSS is not supported on this GPU / driver (slIsFeatureSupported %d)", static_cast<int>(sup));
            return nullptr;
        }
        if (s.feature_fn(sl::kFeatureDLSS, "slDLSSSetOptions", reinterpret_cast<void*&>(s.set_options)) != sl::Result::eOk || !s.set_options ||
            s.feature_fn(sl::kFeatureDLSS, "slDLSSGetOptimalSettings", reinterpret_cast<void*&>(s.optimal)) != sl::Result::eOk || !s.optimal) {
            NXLOG_E(kTag, "the DLSS plugin functions are missing");
            return nullptr;
        }
        s.free_resources = reinterpret_cast<PFun_slFreeResources*>(streamline_proc("slFreeResources"));
        inst = new Dlss(dev);
        NXLOG_I(kTag, "DLSS available through NVIDIA NGX (sl-ngx)");
    }
    if (inst) inst->set_dlaa(dlaa);
    return inst;
}

}  // namespace nxrt::extras
