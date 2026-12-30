// SPDX-License-Identifier: GPL-3.0-or-later
// xc3_film: tells the runtime when the game looks for a film's picture ([media] film_pace).
//
// The game's movie thread keeps two pictures and names the last finished one. Once a frame 0x7100f93ec0 looks which one that is and sets up
// the job that copies it into the frame's own memory. That function is reached through a vtable, so it is wrapped in the function table and
// no lifter site is needed.
#include <cstdint>
#include <cstring>

#include "nxrt/abi.h"
#include "nxrt/dispatch.h"
#include "nxrt/log.h"
#include "nxrt/video_codec.h"
#include "nxrt/write_watch.h"

namespace {
#ifndef _WIN32
nxrt::GuestFn g_copy = nullptr;
void copy_picture(Ctx* c) {
    // The movie job copies two luma rows and one chroma row at a time.
    // Only the tightly packed NV12 case overwrites this whole contiguous range.
    const auto* job = reinterpret_cast<const uint8_t*>(c->x[0]);
    uint64_t src, dst;
    uint32_t layout[5];
    std::memcpy(&src, job + 0x48, sizeof src);
    std::memcpy(&dst, job + 0x50, sizeof dst);
    std::memcpy(layout, job + 0x58, sizeof layout);
    const auto [format, width, height, pitch, rows] = layout;
    if (src && dst && format == 1 && width == pitch && height == rows &&
        width == 3840 && height == 2160)
        nxrt::mem::ww::prepare_vamm_write(dst, uint64_t(width) * height * 3 / 2);
    g_copy(c);
}
#endif

nxrt::GuestFn g_look = nullptr;
void look(Ctx* c) {
    if (c->x[5] & 1) nxrt::media::film_picture_taken();   // without the flag it returns at once
    g_look(c);
}
}  // namespace

void xc3_film_install(uint64_t main_base) {
#ifndef _WIN32
    const uint64_t copy_at = main_base + 0xf93cc0;
    g_copy = nxrt::fn_lookup(copy_at);
    if (g_copy) nxrt::fn_register(copy_at, copy_picture);
#endif
    const uint64_t at = main_base + 0xf93ec0;
    g_look = nxrt::fn_lookup(at);
    if (g_look) nxrt::fn_register(at, look);
    else NXLOG_W("xc3", "film: no lifted function at 0x%llx", static_cast<unsigned long long>(at));
}
