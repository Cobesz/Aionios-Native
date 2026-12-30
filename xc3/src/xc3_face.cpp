// SPDX-License-Identifier: GPL-3.0-or-later
// At exactly zero blend the model update takes a shortcut (main+0x10ca188)
// which consumes the current sample even when another picture will use it.
// The usual blend (main+0x10c9ef0) consumes it only on the last picture of
// the step. Keep the sample valid until then. The game still computes every
// weight, including its own timing, holds and cuts.
#include "xc3_face.h"
#include "nxrt/abi.h"
#include "nxrt/dispatch.h"
#include "nxrt/log.h"
#include "nxrt/memory.h"

namespace {
constexpr uint64_t kUpdate = 0x1030c10, kTick = 0x1be6c9b, kCut = 0x1bef0aa, kReadPhase = 0x1b408e0;
constexpr uint64_t kController = 0xd38, kPose = 0x78, kFactor = 0x70;
constexpr uint64_t kNames = 8, kSamples = 0x10, kCount = 0x20, kStride = 0x24;
constexpr unsigned kMaxChannels = 256;
uint64_t base;
nxrt::GuestFn original;

template <class T> T read_at(uint64_t addr) {
    T v;
    std::memcpy(&v, reinterpret_cast<const void*>(addr), sizeof v);
    return v;
}

void update(Ctx* c) {
    const uint64_t model = c->x[0];
    const uint64_t ctrl = read_at<uint64_t>(model + kController);
    if (!ctrl || read_at<uint8_t>(base + kTick) || read_at<uint8_t>(base + kCut)) return original(c);
    const unsigned phase = read_at<uint32_t>(base + kReadPhase);
    const unsigned count = read_at<uint16_t>(ctrl + kCount);
    const uint64_t samples = read_at<uint64_t>(ctrl + kSamples);
    if (phase >= 3 || !count || count > kMaxChannels || !samples) return original(c);

    // Keep only this call's flags. The third slot belongs to the writer.
    uint8_t flags[kMaxChannels];
    for (unsigned i = 0; i < count; ++i)
        flags[i] = read_at<uint8_t>(samples + i * kStride + phase);
    original(c);

    const uint64_t pose = read_at<uint64_t>(model + kPose);
    if (!pose || read_at<float>(pose + kFactor) != 0.0f || read_at<uint64_t>(model + kController) != ctrl ||
        read_at<uint64_t>(ctrl + kSamples) != samples || read_at<uint16_t>(ctrl + kCount) != count) return;
    const uint64_t file = read_at<uint64_t>(ctrl), names = read_at<uint64_t>(ctrl + kNames);
    if (!file || !names || !nxrt::mem::is_mapped(names, count * 16)) return;
    const unsigned next = (phase + 1) % 3;
    for (unsigned i = 0; i < count; ++i) {
        auto* channel = reinterpret_cast<uint8_t*>(samples + i * kStride);
        if (channel[phase] || !xc3::face::paired(flags[i], channel[next], channel[4] & 1)) continue;
        const uint64_t name = file + read_at<uint32_t>(names + 16 * i);
        if (nxrt::mem::is_mapped(name, 6) && xc3::face::expression(reinterpret_cast<const char*>(name)))
            channel[phase] = flags[i];
    }
}
}  // namespace

void xc3_face_install(uint64_t main_base) {
    base = main_base;
    original = nxrt::fn_lookup(base + kUpdate);
    if (original) nxrt::fn_register(base + kUpdate, update);
    else NXLOG_W("xc3", "facial animation: model update unavailable, left to the game");
}
