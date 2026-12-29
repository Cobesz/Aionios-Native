// SPDX-License-Identifier: GPL-3.0-or-later
// Linux build only: the Windows/vendor-only graphics backends reduced to their portable fallback (ADR 0002).
//  - NVIDIA Streamline / DLSS / DLAA and DLSS Frame Generation: no native Linux runtime -> option stays visible and
//    reports unavailable; FSR frame generation, NIS and TAAU remain available (src/gfx/extras/framegen_linux.cpp,
//    src/gfx/extras/framegen_ffx.cpp, nis_spatial.cpp, taau.cpp).
//  - RenHDrum HD Rumble: renhdrum.dll is Windows-only -> init() returns false and the play layer keeps SDL rumble.
//  - Win32 display HDR query: no advanced-colour state to read; HDR on Linux is driven by the Vulkan swapchain and the
//    Wayland/Gamescope HDR path (vk_renderer.cpp).
#include <volk.h>

#include <cstdint>
#include <string>

#include "nxrt/config.h"
#include "nxrt/hd_rumble.h"
#include "nxrt/log.h"
#include "nxrt/movie.h"

#include "extras/temporal.h"
#include "extras/win_display.h"

namespace nxrt::extras {

// ---- Streamline / DLSS: unavailable on Linux ----------------------------------------------------------------
void set_dlss_preset_live(const char*) {}
std::string dlss_preset_current() { return "default"; }
bool temporal_dlss_available() { return false; }
bool temporal_dlss_started() { return false; }
TemporalBackend* temporal_dlss(void*, bool) { return nullptr; }
PFN_vkGetInstanceProcAddr streamline_preinit() { return nullptr; }
bool streamline_framegen_available() { return false; }
void streamline_check_framegen(VkPhysicalDevice) {}
void streamline_shutdown() {}
void* streamline_proc(const char*) { return nullptr; }

// ---- Windows display HDR query: no answer on Linux -----------------------------------------------------------
bool query_display_hdr(void*, DisplayHdrInfo* out) {
    if (!out) return false;
    *out = DisplayHdrInfo{};
    out->valid = false;
    out->sdr_white_nits = 80.f;
    std::snprintf(out->how, sizeof out->how, "not queried on Linux (HDR is driven by the Vulkan swapchain)");
    return false;
}

}  // namespace nxrt::extras

// ---- Media Foundation movies (Switch 1 path): not used by the XC3 Switch 2 build, and unavailable without MF ---------
namespace nxrt::media {
bool install_movie_hle() { return false; }
const char* const* movie_import_names(size_t* count) { if (count) *count = 0; return nullptr; }
MovieStats movie_stats() { return MovieStats{}; }
}  // namespace nxrt::media

namespace nxrt::hdrumble {
bool init() {
    NXLOG_I("hdrumble", "HD Rumble (RenHDrum) is Windows-only; the plain SDL rumble stays in use on Linux");
    return false;
}
void shutdown() {}
void set_enabled(bool) {}
void pad_opened(void*) {}
void pad_closed(void*) {}
bool pad_claimed(void*) { return false; }
bool vibration(int, bool, float, float, float, float) { return false; }
const char* status() { return "HD Rumble unavailable on Linux (Windows-only RenHDrum); SDL rumble in use"; }
}  // namespace nxrt::hdrumble
