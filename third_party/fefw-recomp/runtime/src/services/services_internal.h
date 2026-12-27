// SPDX-License-Identifier: GPL-3.0-or-later
// Internal to src/services/: the per-service registration hooks that services::register_all() / reset_all() call.
// Each service file defines its own pair; a service that has nothing to reset defines an empty reset.
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

#include "nxrt/input_source.h"
#include "nxrt/ipc.h"
#include "nxrt/services.h"

namespace nxrt::services {

// Resolves a host directory path component by component, matching directory names case-insensitively when the exact
// spelling is absent (Linux's filesystems are case-sensitive; Windows callers assume case-insensitive names). Returns
// the input unchanged when nothing matches, so the caller's own error message still names the original path.
inline std::string resolve_host_dir_ci(const std::string& path) {
    std::filesystem::path in(path);
    if (in.empty()) return path;
    std::error_code ec;
    if (std::filesystem::is_directory(in, ec)) return path;
    std::filesystem::path cur;
    for (const auto& part : in) {
        const std::filesystem::path exact = cur / part;
        if (std::filesystem::exists(exact, ec)) { cur = exact; continue; }
        const std::filesystem::path parent = cur.empty() ? std::filesystem::path(".") : cur;
        const std::string want = part.string();
        bool found = false;
        std::error_code dec;
        for (std::filesystem::directory_iterator it(parent, std::filesystem::directory_options::skip_permission_denied, dec), end;
             !dec && it != end; it.increment(dec)) {
            const std::string have = it->path().filename().string();
            if (have.size() != want.size()) continue;
            bool same = true;
            for (size_t i = 0; i < have.size(); ++i) {
                const unsigned char a = static_cast<unsigned char>(have[i]), b = static_cast<unsigned char>(want[i]);
                if (std::tolower(a) != std::tolower(b)) { same = false; break; }
            }
            if (same) { cur = it->path(); found = true; break; }
        }
        if (!found) return path;
    }
    return cur.string();
}

// Registers `name` in the ipc registry and records it for registered_names().
void add(const std::string& name, ipc::ServiceFactory f);

// Convenience for "a service made of a command table": builds a Service named `name`, lets `setup` add its commands.
std::shared_ptr<ipc::Service> make_iface(const char* name, const std::function<void(ipc::Service&)>& setup);

// Forwards one stored vibration value to the sink registered with nxrt::hid::set_vibration_sink (input_source.cpp). npad_slot is the input
// slot (0..9), hand 0 = left or the only device, 1 = right. Does nothing when no sink is registered.
void vibration_dispatch(uint32_t npad_slot, int hand, const nxrt::hid::VibrationValue& v);

void register_fs();          void fs_reset();          // fs.cpp          fsp-srv (+ fsp-ldr, fsp-pr stubs)
void register_settings();    void settings_reset();    // settings.cpp    set, set:sys
void register_time();        void time_reset();        // time.cpp        time:u, time:a, time:s, time:r
void register_power();       void power_reset();       // power.cpp       apm, apm:p, apm:am, psm
void register_logfault();    void logfault_reset();    // logfault.cpp    lm, fatal:u, fatal:p, err:u
void register_am();          void am_reset();          // am.cpp          appletOE (appletAE)
void register_acc();         void acc_reset();         // acc.cpp         acc:u0, acc:u1
void register_hid();         void hid_reset();         // hid.cpp         hid
void register_pl();          void pl_reset();          // pl.cpp          pl:u (pl:s)
void register_network();     void network_reset();     // network.cpp     nifm, bsd, ssl, nim, friend, prepo, pctl, bcat, ldn, nsd, ...
void register_misc();        void misc_reset();        // misc.cpp        csrng, ldr:ro, mm:u, hwopus, aoc:u, caps, mii, irs, nfc, nfp, ...
void register_audio();       void audio_reset();       // audio.cpp       audren:u (calls the two below)
void register_audio_out();   void audio_out_reset();   // audio_out.cpp   audout:u, audin:u
std::shared_ptr<ipc::Service> audio_out_manager();   std::shared_ptr<ipc::Service> audio_in_manager();   // for aud:u (Switch 2)
void register_vi_nv();       void vi_nv_reset();       // vi_nv.cpp       vi:u (vi:m, vi:s), nvdrv (nvdrv:a, nvdrv:s)

// album.cpp: caps:su (photos saved as PNG into the album folder), registered by register_misc().
std::shared_ptr<ipc::Service> make_screenshot_app();
// The album folder: [album] dir (default "album"), a relative path taken from the exe's folder.
std::filesystem::path album_dir();
// Writes `width` x `height` linear RGBA8 pixels as a 24-bit PNG (alpha dropped). False, with the failing step in `err`, on error.
bool album_write_png(const std::filesystem::path& file, const uint8_t* rgba, uint32_t width, uint32_t height, std::string* err);

}  // namespace nxrt::services
