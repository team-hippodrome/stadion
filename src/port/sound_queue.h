// What the two sound outputs (audio_out.cpp: the game, gb_audio_out.cpp: the GB Tower) share: how much sound to keep
// queued, and how the sound device is opened.
#pragma once

#include <SDL3/SDL.h>
#include "web_audio.h" // (web build: an AudioWorklet instead of SDL's audio device)

#include <algorithm>
#include <cstdio>

#include "sound_settings.h"

namespace Port {

// The queue target. It starts at the platform's target for the chosen Sound delay. Each time the queue runs dry it
// grows by half, up to kMax (the host's frames come too unevenly for it: a slow GPU, a loading hitch). One hitch can
// empty the queue several times within a second, which counts once. When the sound has been fine for a while the target
// sinks back, so that a hitch does not delay the sound for the rest of the session.
// Where the small queue really is too small, each failed try doubles the wait before the next one.
class AdaptiveQueueTarget {
public:
    static constexpr double kMax = 0.120;     // s
    static constexpr double kHold = 10.0;     // s without running dry before the target sinks
    static constexpr double kMaxHold = 320.0; // s
    static constexpr double kSink = 0.004;    // s per second: 0.4 % faster playback while it sinks, inaudible
    static constexpr double kOneHitch = 1.0;  // s: the queue running dry again this soon after the target grew
    static constexpr double kForget = 60.0;   // s at the base target after which earlier failed tries are forgotten

    void Reset(double base) {
        mBase = mTarget = base;
        mCalm = mAtBase = 0.0;
        mSinceGrown = kOneHitch;
        mHold = kHold;
        mSank = false;
    }
    double Get() const {
        return mTarget;
    }
    // The queue ran dry at a moment that counts (not in a long stall, which no queue covers). True if the target grew.
    bool RanDry() {
        if (mSank) mHold = std::min(mHold * 2.0, kMaxHold);
        mSank = false;
        mCalm = mAtBase = 0.0;
        if (mTarget >= kMax || mSinceGrown < kOneHitch) return false;
        mSinceGrown = 0.0;
        mTarget = std::min(mTarget * 1.5, kMax);
        return true;
    }
    // Once per buffer; dt: seconds since the previous one.
    void Advance(double dt) {
        mSinceGrown += dt;
        mCalm += dt;
        if (mTarget > mBase) {
            if (mCalm >= mHold) {
                mTarget = std::max(mBase, mTarget - kSink * dt);
                mSank = true;
            }
        } else if ((mAtBase += dt) >= kForget) {
            mHold = kHold;
            mSank = false;
        }
    }

private:
    double mBase = 0.070, mTarget = 0.070;
    double mCalm = 0.0;   // s since the queue last ran dry
    double mSinceGrown = kOneHitch; // s since the target last grew
    double mAtBase = 0.0; // s at the base target
    double mHold = kHold;
    bool mSank = false; // the target has sunk since it last grew
};

// Playback speed follows the fill level: a PI control around the target, on the smoothed level (the device takes the
// queue in chunks of several ms). A real device needs ~0.3 % (the host paces frames at 60 Hz, the N64 at ~59.83 Hz);
// imprecise ones (SDL's disk driver: ~3 % slow) up to 3 %. The gains are per second and per second of fill error: the
// loop settles in ~30 s, critically damped (w ~ 0.1/s, zeta ~ 0.8), so the ratio moves by hundredths of a percent, never
// audibly. (It used to step per buffer with a strong integral: an underdamped ~10 s oscillation of up to +-1.5 %, a
// wobbling pitch.) Two things keep a hitch short: the integral only counts errors up to kFar, or it would wind up and
// overshoot into an empty queue, and a queue that is more than kFar too long (the device lost time) is played up to
// 1 % faster still until it is back in range, instead of staying late for half a minute.
inline double QueuePlaybackRatio(double average, double target, double dt, double& integral) {
    constexpr double kKp = 0.16, kKi = 0.01, kFar = 0.030, kCatchUp = 0.2;
    const double err = average - target; // s
    integral = std::clamp(integral + std::clamp(err, -kFar, kFar) * kKi * dt, -0.03, 0.03);
    const double catchUp = std::clamp((err - kFar) * kCatchUp, 0.0, 0.010);
    return std::clamp(1.0 + integral + std::clamp(err * kKp, -0.005, 0.005) + catchUp, 0.97, 1.03);
}

// Opens the default playback device (paused) for a stream of the given format.
inline SDL_AudioStream* OpenSoundStream(const SDL_AudioSpec& spec) {
#if defined(__ANDROID__)
    // Left alone, SDL opens the device at 44100 Hz (its minimum: the game's sound is 32006 Hz) in blocks of 1024
    // samples. It then keeps up to three blocks of its own and AAudio two more, about 115 ms behind our queue, and a
    // rate that is not the device's own (48000 Hz nearly everywhere) can rule out AAudio's low latency path. So ask for
    // 48000 Hz and blocks of 512 (about 55 ms); SDL converts the stream. Blocks of 256 are too small for SDL's audio
    // thread on a busy machine: it falls behind, and the queue grows instead. Sound delay "Long" keeps the large
    // blocks, for devices that crackle. (SDL_AUDIO_DEVICE_SAMPLE_FRAMES, e.g. from port_env.txt, overrides the size.)
    const bool setFrames = GetSoundSettings().delay != 2 && SDL_GetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES) == nullptr &&
                           SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");
    const SDL_AudioSpec deviceSpec = { spec.format, spec.channels, 48000 };
    SDL_AudioStream* stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &deviceSpec, nullptr, nullptr);
    if (setFrames) {
        SDL_ResetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES);
    }
    if (stream != nullptr && !SDL_SetAudioStreamFormat(stream, &spec, nullptr)) {
        SDL_DestroyAudioStream(stream);
        stream = nullptr;
    }
    return stream;
#else
    return SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
#endif
}

#if defined(__ANDROID__)
// The queue target on Android before the Sound delay setting: a game retrace plus the device's block, and at least
// 40 ms (Short: 24 ms), because phones pace frames less evenly than a Mac.
inline double AndroidQueueTarget(SDL_AudioStream* stream, double fallback) {
    SDL_AudioSpec spec = {};
    int frames = 0;
    double target = fallback;
    if (SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(stream), &spec, &frames) && spec.freq > 0 && frames > 0) {
        target = std::clamp(1.0 / 59.826 + (double)frames / spec.freq, 0.040, fallback);
    }
    // always logged (adb logcat -s stadion): which device a report about sound comes from
    fprintf(stderr, "[audio-out] Android device %d Hz, blocks of %d samples, queue target %.1f ms\n", spec.freq, frames,
            SoundQueueTarget(target) * 1000);
    return target;
}
#endif

} // namespace Port
