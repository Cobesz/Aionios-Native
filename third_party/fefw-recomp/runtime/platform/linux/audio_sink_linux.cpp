// SPDX-License-Identifier: GPL-3.0-or-later
// Linux build only: host audio output through SDL3 (PipeWire/PulseAudio/ALSA as SDL finds them). This is the Linux
// counterpart of src/services/audio_xaudio2.cpp: same AudioSink contract (include/nxrt/audio_sink.h), selected by
// make_xaudio2_sink() so the audio services and the [audio] settings work unchanged.
#include "nxrt/audio_sink.h"

#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <vector>

#include "nxrt/config.h"
#include "nxrt/log.h"

namespace nxrt::audio {
namespace {

constexpr const char* kTag = "audio";

class SdlAudioSink final : public AudioSink {
public:
    ~SdlAudioSink() override { close(); }

    bool open(uint32_t sample_rate, uint32_t channels) override {
        close();
        if (sample_rate == 0 || (channels != 2 && channels != 6 && channels != 1)) return false;
        if (!SDL_WasInit(SDL_INIT_AUDIO)) {
            if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
                NXLOG_W(kTag, "sdl audio: SDL_InitSubSystem(AUDIO) failed: %s", SDL_GetError());
                return false;
            }
        }
        SDL_AudioSpec spec{};
        spec.format = SDL_AUDIO_S16;
        spec.channels = static_cast<int>(channels);
        spec.freq = static_cast<int>(sample_rate);
        {
            std::lock_guard lk(mu_);
            stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
            if (!stream_) {
                NXLOG_W(kTag, "sdl audio: cannot open an output device: %s", SDL_GetError());
                return false;
            }
            rate_ = sample_rate;
            channels_ = channels;
            stats_.sample_rate = sample_rate;
            applied_volume_ = effective_volume();
            SDL_ResumeAudioStreamDevice(stream_);
        }
        NXLOG_I(kTag, "sdl audio: opened %u Hz, %u channels, volume %.2f", sample_rate, channels, applied_volume_);
        return true;
    }

    void close() override {
        SDL_AudioStream* s = nullptr;
        {
            std::lock_guard lk(mu_);
            s = stream_;
            stream_ = nullptr;
        }
        if (s) {
            SDL_DestroyAudioStream(s);
            NXLOG_I(kTag, "%s", format_stats(name(), stats()).c_str());
        }
    }

    uint32_t write(const int16_t* pcm, uint32_t frames) override {
        if (!pcm || frames == 0) return 0;
        std::lock_guard lk(mu_);
        stats_.frames_written += frames;
        if (!stream_) {
            stats_.frames_dropped += frames;
            return 0;
        }
        const float vol = effective_volume();
        const size_t samples = static_cast<size_t>(frames) * channels_;
        std::vector<int16_t> scaled;
        const int16_t* data = pcm;
        if (vol != 1.0f) {
            scaled.resize(samples);
            for (size_t i = 0; i < samples; ++i) {
                const float v = static_cast<float>(pcm[i]) * vol;
                scaled[i] = static_cast<int16_t>(std::clamp(v, -32768.0f, 32767.0f));
            }
            data = scaled.data();
        }
        const int bytes = static_cast<int>(samples * sizeof(int16_t));
        if (!SDL_PutAudioStreamData(stream_, data, bytes)) {
            stats_.frames_dropped += frames;
            return 0;
        }
        stats_.frames_accepted += frames;
        const uint64_t queued = static_cast<uint64_t>(SDL_GetAudioStreamQueued(stream_));
        const uint32_t qf = static_cast<uint32_t>(queued / (channels_ * sizeof(int16_t)));
        stats_.queued_peak_frames = std::max(stats_.queued_peak_frames, qf);
        applied_volume_ = vol;
        return frames;
    }

    uint32_t queued_frames() override {
        std::lock_guard lk(mu_);
        if (!stream_) return 0;
        const uint64_t queued = static_cast<uint64_t>(SDL_GetAudioStreamQueued(stream_));
        return static_cast<uint32_t>(queued / (channels_ * sizeof(int16_t)));
    }

    bool has_device_clock() const override { return true; }
    const char* name() const override { return "sdl"; }
    SinkStats stats() override {
        std::lock_guard lk(mu_);
        return stats_;
    }

private:
    mutable std::mutex mu_;
    SDL_AudioStream* stream_ = nullptr;
    uint32_t rate_ = 0;
    uint32_t channels_ = 2;
    float applied_volume_ = 1.0f;
    SinkStats stats_{};
};

}  // namespace

// Same entry point the XAudio2 sink provides: [audio] sink auto/xaudio2 use it; on Linux it is the SDL3 device sink.
std::shared_ptr<AudioSink> make_xaudio2_sink() { return std::make_shared<SdlAudioSink>(); }

}  // namespace nxrt::audio

// The display size for GetSystemMetrics(SM_CXSCREEN/SM_CYSCREEN) (xc3_boot's default window size) through SDL3.
extern "C" void nxrt_linux_display_size(int* w, int* h) {
    const SDL_DisplayID d = SDL_GetPrimaryDisplay();
    const SDL_DisplayMode* mode = d ? SDL_GetDesktopDisplayMode(d) : nullptr;
    if (mode) {
        if (w) *w = mode->w;
        if (h) *h = mode->h;
    } else {
        if (w) *w = 1920;
        if (h) *h = 1080;
    }
}
