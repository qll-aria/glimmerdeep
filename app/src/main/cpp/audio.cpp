#include "audio.h"
#include "math_types.h"
#include <cmath>
#include <algorithm>
#include <android/log.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GlimmerAudio", __VA_ARGS__)

namespace gd {

namespace {
aaudio_data_callback_result_t sAudioCallback(
    AAudioStream* /*stream*/, void* userData, void* audioData, int32_t numFrames) {
    auto* eng = static_cast<AudioEngine*>(userData);
    return eng->onAudioReady(static_cast<float*>(audioData), numFrames);
}

inline float fastNoise(uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return (static_cast<float>(s & 0xFFFFu) / 32768.0f) - 1.0f;
}

inline float triWave(float phase) {
    float f = phase - std::floor(phase);
    return 4.0f * std::fabs(f - 0.5f) - 1.0f;
}
} // namespace

AudioEngine::~AudioEngine() {
    stop();
}

void AudioEngine::start() {
    if (stream_) return;

    AAudioStreamBuilder* builder = nullptr;
    if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK || !builder) return;

    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount(builder, 2);
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setDataCallback(builder, sAudioCallback, this);

    aaudio_result_t res = AAudioStreamBuilder_openStream(builder, &stream_);
    AAudioStreamBuilder_delete(builder);

    if (res != AAUDIO_OK || !stream_) {
        LOGI("Failed to open AAudio stream: %d", res);
        stream_ = nullptr;
        return;
    }

    sampleRate_ = AAudioStream_getSampleRate(stream_);
    channelCount_ = AAudioStream_getChannelCount(stream_);
    if (sampleRate_ <= 0) sampleRate_ = 48000;

    res = AAudioStream_requestStart(stream_);
    if (res != AAUDIO_OK) {
        LOGI("Failed to start AAudio stream: %d", res);
        AAudioStream_close(stream_);
        stream_ = nullptr;
    }
}

void AudioEngine::stop() {
    if (!stream_) return;
    AAudioStream_requestStop(stream_);
    AAudioStream_close(stream_);
    stream_ = nullptr;
}

void AudioEngine::playSfx(SfxId id, float pan, float gain) {
    uint32_t head = qHead_.load(std::memory_order_relaxed);
    uint32_t next = (head + 1) % kQueueSize;
    if (next == qTail_.load(std::memory_order_acquire)) return;
    queue_[head] = {id, clampf(pan, -1.0f, 1.0f), clampf(gain, 0.0f, 1.5f)};
    qHead_.store(next, std::memory_order_release);
}

void AudioEngine::setMood(MusicMood mood) {
    mood_.store(static_cast<uint8_t>(mood), std::memory_order_relaxed);
}

void AudioEngine::setVolumes(float sfxVol, float bgmVol) {
    sfxVol_.store(clampf(sfxVol, 0.0f, 1.0f), std::memory_order_relaxed);
    bgmVol_.store(clampf(bgmVol, 0.0f, 1.0f), std::memory_order_relaxed);
}

void AudioEngine::spawnVoice(const Cmd& cmd) {
    Voice* slot = nullptr;
    float maxT = -1.0f;
    for (auto& v : voices_) {
        if (!v.active) { slot = &v; break; }
        if (v.t > maxT) { maxT = v.t; slot = &v; }
    }
    if (!slot) return;
    slot->active = true;
    slot->id = cmd.id;
    slot->t = 0.0f;
    slot->phase = 0.0f;
    slot->phase2 = 0.0f;
    slot->pan = cmd.pan;
    slot->gain = cmd.gain;
    bgmRng_ ^= bgmRng_ << 13; bgmRng_ ^= bgmRng_ >> 17; bgmRng_ ^= bgmRng_ << 5;
    slot->noiseState = bgmRng_ ^ (static_cast<uint32_t>(cmd.id) * 2654435761u + 17u);

    switch (cmd.id) {
        case SfxId::Slash:      slot->duration = 0.15f; break;
        case SfxId::Hit:        slot->duration = 0.17f; break;
        case SfxId::PogoClang:  slot->duration = 0.28f; break;
        case SfxId::Jump:       slot->duration = 0.17f; break;
        case SfxId::DoubleJump: slot->duration = 0.26f; break;
        case SfxId::WallJump:   slot->duration = 0.16f; break;
        case SfxId::Dash:       slot->duration = 0.24f; break;
        case SfxId::SlamWhoosh: slot->duration = 0.22f; break;
        case SfxId::SlamImpact: slot->duration = 0.48f; break;
        case SfxId::HealTick:   slot->duration = 0.14f; break;
        case SfxId::HealDone:   slot->duration = 0.62f; break;
        case SfxId::Hurt:       slot->duration = 0.34f; break;
        case SfxId::Parry:      slot->duration = 0.42f; break;
        case SfxId::Unlock:     slot->duration = 1.15f; break;
        case SfxId::BossRoar:   slot->duration = 0.80f; break;
        case SfxId::ShrineSave: slot->duration = 0.65f; break;
        case SfxId::WallBreak:  slot->duration = 0.50f; break;
        case SfxId::MenuMove:     slot->duration = 0.07f; break;
        case SfxId::MenuSelect:   slot->duration = 0.18f; break;
        case SfxId::BashLock:     slot->duration = 0.24f; break;
        case SfxId::BashLaunch:   slot->duration = 0.30f; break;
        case SfxId::SpellCast:    slot->duration = 0.38f; break;
        case SfxId::PerfectDodge: slot->duration = 0.26f; break;
        case SfxId::BossStagger:  slot->duration = 0.52f; break;
        case SfxId::HarpoonCast:      slot->duration = 0.22f; break;
        case SfxId::ShriekCast:       slot->duration = 0.56f; break;
        case SfxId::LaserBeam:        slot->duration = 0.44f; break;
        case SfxId::TalismanStick:    slot->duration = 0.16f; break;
        case SfxId::TalismanDetonate: slot->duration = 0.48f; break;
        case SfxId::ButterflySummon:  slot->duration = 0.50f; break;
        case SfxId::ButterflySnap:    slot->duration = 0.36f; break;
        case SfxId::Footstep:         slot->duration = 0.055f; break;
        case SfxId::Land:             slot->duration = 0.15f; break;
        case SfxId::WallSlide:        slot->duration = 0.14f; break;
        case SfxId::EnemyDeath:       slot->duration = 0.28f; break;
        case SfxId::MenuDeny:         slot->duration = 0.10f; break;
        // Protagonist FX pack (appended after locked 0..35)
        case SfxId::ClawlineCast:          slot->duration = 0.22f; break;
        case SfxId::ClawlineZip:           slot->duration = 0.26f; break;
        case SfxId::ClawlineHook:          slot->duration = 0.26f; break;
        case SfxId::ThreadStormCast:       slot->duration = 0.50f; break;
        case SfxId::CrossStitchCast:       slot->duration = 0.30f; break;
        case SfxId::CrossStitchCut:        slot->duration = 0.17f; break;
        case SfxId::SilkStepCast:          slot->duration = 0.26f; break;
        case SfxId::SilkSnareCast:         slot->duration = 0.30f; break;
        case SfxId::SilkSnareCatch:        slot->duration = 0.28f; break;
        case SfxId::PhantomFlurryCast:     slot->duration = 0.24f; break;
        case SfxId::TaiChiParryCast:       slot->duration = 0.28f; break;
        case SfxId::UnboundedCounterCast:  slot->duration = 0.56f; break;
        case SfxId::VajraAegisCast:        slot->duration = 0.72f; break;
        case SfxId::MountainBreakerWindup: slot->duration = 0.18f; break;
        case SfxId::MountainBreakerQuake:  slot->duration = 0.62f; break;
        case SfxId::AstralBashLock:        slot->duration = 0.26f; break;
        case SfxId::SpiritBeamCast:        slot->duration = 0.44f; break;
        case SfxId::AbyssShriekCast:       slot->duration = 0.62f; break;
        case SfxId::SpiritSentryCast:      slot->duration = 0.36f; break;
        case SfxId::SpiritSentryShot:      slot->duration = 0.16f; break;
        case SfxId::BlinkArrowCast:        slot->duration = 0.26f; break;
        case SfxId::BlinkArrowWarp:        slot->duration = 0.34f; break;
        case SfxId::StarfallNovaCast:      slot->duration = 0.60f; break;
        case SfxId::StarfallNovaImpact:    slot->duration = 0.42f; break;
    }
}

float AudioEngine::renderVoice(Voice& v, float dt) {
    v.t += dt;
    if (v.t >= v.duration) {
        v.active = false;
        return 0.0f;
    }
    float u = v.t / v.duration;
    float s = 0.0f;

    switch (v.id) {
        case SfxId::Slash: {
            // Layered silk-blade cut: bright shimmer + sweeping body + airy rip
            float cutFreq = lerpf(980.0f, 260.0f, u * u);
            v.phase += cutFreq * dt;
            v.phase2 += lerpf(2450.0f, 1480.0f, u) * dt;
            float envBody = std::sin(std::min(1.0f, u * 9.0f) * kPi * 0.5f) * (1.0f - u * 0.68f);
            float shimmerEnv = std::exp(-u * 6.5f) * std::min(1.0f, u * 26.0f);
            float air = fastNoise(v.noiseState) * std::exp(-u * 4.8f) * std::min(1.0f, u * 18.0f) * 0.50f;
            s = (triWave(v.phase) * 0.40f + std::sin(v.phase2 * kTwoPi) * 0.18f * shimmerEnv +
                 std::sin(v.phase * kTwoPi) * 0.24f + air) * envBody * 0.52f;
            break;
        }
        case SfxId::Hit: {
            // Crisp impact: sub punch + resonant body + bright crack transient
            float freq = lerpf(225.0f, 62.0f, u);
            v.phase += freq * dt;
            v.phase2 += lerpf(1180.0f, 420.0f, u) * dt;
            float env = std::exp(-u * 5.5f);
            float crack = fastNoise(v.noiseState) * std::exp(-u * 16.0f) * 0.62f;
            float snap = std::sin(v.phase2 * kTwoPi) * std::exp(-u * 13.0f) * 0.34f;
            s = (std::sin(v.phase * kTwoPi) * 0.76f + std::sin(v.phase2 * kTwoPi) * 0.16f + snap + crack) * env * 0.70f;
            break;
        }
        case SfxId::PogoClang: {
            // Luminous steel-bud clang with sparkle overtone + contact tick
            v.phase += 1520.0f * dt;
            v.phase2 += 2290.0f * dt;
            float env = std::exp(-u * 6.8f);
            float spark = std::sin(v.t * 3170.0f * kTwoPi) * std::exp(-u * 11.0f) * 0.20f;
            float ring = (std::sin(v.phase * kTwoPi) * 0.56f + std::sin(v.phase2 * kTwoPi) * 0.42f) * env * 0.56f;
            s = ring + spark + fastNoise(v.noiseState) * std::exp(-u * 20.0f) * 0.22f;
            break;
        }
        case SfxId::Jump: {
            // Airy silk-spring lift: rising body + faint chime shimmer + breath
            float freq = lerpf(250.0f, 640.0f, std::sqrt(u));
            v.phase += freq * dt;
            v.phase2 += (freq * 2.02f) * dt;
            float env = (1.0f - u) * std::min(1.0f, u * 12.0f);
            float breath = fastNoise(v.noiseState) * 0.10f * std::sin(u * kPi);
            s = (std::sin(v.phase * kTwoPi) * 0.62f + triWave(v.phase * 2.0f) * 0.18f +
                 std::sin(v.phase2 * kTwoPi) * 0.12f + breath) * env * 0.36f;
            break;
        }
        case SfxId::DoubleJump: {
            // Luminous tumbling double-jump: fifth-step chime + butterfly-like flutter
            float freq = (u < 0.38f) ? 587.33f : 932.33f;
            v.phase += freq * dt;
            v.phase2 += (freq * 1.5f) * dt;
            float env = std::exp(-u * 4.0f) * std::min(1.0f, u * 22.0f);
            float flutter = 0.84f + 0.16f * std::sin(v.t * 46.0f * kTwoPi);
            s = (std::sin(v.phase * kTwoPi) * 0.52f + std::sin(v.phase2 * kTwoPi) * 0.34f +
                 triWave(v.phase * 2.0f) * 0.10f) * env * flutter * 0.44f;
            break;
        }
        case SfxId::WallJump: {
            // Gritty wall kick: short stone scrape + upward silk jet
            float freq = lerpf(300.0f, 780.0f, u);
            v.phase += freq * dt;
            float env = std::exp(-u * 5.4f) * std::min(1.0f, u * 24.0f);
            float scrape = fastNoise(v.noiseState) * (0.26f + 0.18f * std::exp(-u * 8.0f));
            float thump = std::sin(v.t * lerpf(150.0f, 85.0f, u) * kTwoPi) * 0.28f;
            s = (triWave(v.phase) * 0.46f + scrape + thump) * env * 0.40f;
            break;
        }
        case SfxId::Dash: {
            // White-wing R2 burst: silk rip + airy whoosh + soft sub push
            float freq = lerpf(560.0f, 105.0f, u);
            v.phase += freq * dt;
            float env = std::sin(std::min(1.0f, u * 3.2f) * kPi * 0.5f) * (1.0f - u * 0.88f);
            float rip = fastNoise(v.noiseState) * (0.48f + 0.20f * std::exp(-u * 12.0f));
            float sub = std::sin(v.t * lerpf(92.0f, 58.0f, u) * kTwoPi) * 0.34f * std::exp(-u * 4.5f);
            float shimmer = std::sin(v.phase * 2.0f * kTwoPi) * 0.16f * std::exp(-u * 9.0f);
            s = (std::sin(v.phase * kTwoPi) * 0.36f + rip + sub + shimmer) * env * 0.56f;
            break;
        }
        case SfxId::SlamWhoosh: {
            float freq = lerpf(620.0f, 140.0f, u);
            v.phase += freq * dt;
            float env = 1.0f - u * 0.4f;
            s = (triWave(v.phase) * 0.5f + fastNoise(v.noiseState) * 0.25f) * env * 0.45f;
            break;
        }
        case SfxId::SlamImpact: {
            float freq = lerpf(135.0f, 34.0f, std::sqrt(u));
            v.phase += freq * dt;
            v.phase2 += lerpf(920.0f, 320.0f, u) * dt;
            float env = std::exp(-u * 4.2f);
            float n = fastNoise(v.noiseState) * std::exp(-u * 9.0f) * 0.55f;
            s = (std::sin(v.phase * kTwoPi) * 0.9f + std::sin(v.phase2 * kTwoPi) * 0.25f + n) * env * 0.78f;
            break;
        }
        case SfxId::HealTick: {
            // Soft rising jade-bead pulse during Bind
            float freq = lerpf(440.0f, 554.37f, u);
            v.phase += freq * dt;
            v.phase2 += (freq * 2.0f) * dt;
            float env = std::sin(u * kPi);
            s = (std::sin(v.phase * kTwoPi) * 0.20f + std::sin(v.phase2 * kTwoPi) * 0.07f) * env * 0.92f;
            break;
        }
        case SfxId::HealDone: {
            // Warm blossoming release: major-third chime swell with airy glow
            v.phase += 587.33f * dt;
            v.phase2 += 880.0f * dt;
            float env = std::exp(-u * 3.0f) * std::min(1.0f, u * 14.0f);
            float glow = fastNoise(v.noiseState) * 0.08f * std::sin(u * kPi);
            s = (std::sin(v.phase * kTwoPi) * 0.50f + std::sin(v.phase2 * kTwoPi) * 0.44f +
                 std::sin(v.phase * 2.0f * kTwoPi) * 0.14f * std::exp(-u * 5.0f) + glow) * env * 0.52f;
            break;
        }
        case SfxId::Hurt: {
            // Sharp silk-snap sting: fast downward body + bright bite transient
            float freq = lerpf(210.0f, 52.0f, u);
            v.phase += freq * dt;
            v.phase2 += lerpf(980.0f, 260.0f, u) * dt;
            float env = std::exp(-u * 4.4f);
            float n = fastNoise(v.noiseState) * (0.42f + 0.24f * std::exp(-u * 12.0f));
            s = (triWave(v.phase) * 0.62f + std::sin(v.phase2 * kTwoPi) * 0.22f * std::exp(-u * 8.0f) + n) * env * 0.68f;
            break;
        }
        case SfxId::Parry: {
            // Taiji-gong crisp parry: bronze double partial + bright spark transient
            v.phase += 1046.5f * dt;
            v.phase2 += 1567.98f * dt;
            float env = std::exp(-u * 4.4f) * std::min(1.0f, u * 30.0f);
            float spark = std::sin(v.t * 3135.0f * kTwoPi) * std::exp(-u * 13.0f) * 0.24f;
            float air = fastNoise(v.noiseState) * std::exp(-u * 18.0f) * 0.28f;
            s = (std::sin(v.phase * kTwoPi) * 0.56f + std::sin(v.phase2 * kTwoPi) * 0.48f +
                 std::sin(v.phase * 2.0f * kTwoPi) * 0.14f * std::exp(-u * 6.0f) + spark + air) * env * 0.66f;
            break;
        }
        case SfxId::Unlock: {
            static constexpr float notes[5] = {293.66f, 349.23f, 440.0f, 587.33f, 880.0f};
            int idx = std::min(4, static_cast<int>(u * 5.0f));
            float localU = (u * 5.0f) - static_cast<float>(idx);
            v.phase += notes[idx] * dt;
            v.phase2 += (notes[idx] * 2.0f) * dt;
            float env = std::exp(-localU * 2.6f) * (1.0f - u * 0.35f);
            s = (std::sin(v.phase * kTwoPi) * 0.65f + std::sin(v.phase2 * kTwoPi) * 0.25f) * env * 0.55f;
            break;
        }
        case SfxId::BossRoar: {
            float freq = lerpf(110.0f, 48.0f, u) + std::sin(v.t * 32.0f) * 14.0f;
            v.phase += freq * dt;
            float env = std::sin(std::min(1.0f, u * 3.0f) * kPi * 0.5f) * std::exp(-u * 2.0f);
            float n = fastNoise(v.noiseState) * 0.3f;
            s = (triWave(v.phase) * 0.75f + n) * env * 0.68f;
            break;
        }
        case SfxId::ShrineSave: {
            v.phase += 523.25f * dt;
            v.phase2 += 783.99f * dt;
            float env = std::exp(-u * 3.0f) * std::min(1.0f, u * 12.0f);
            s = (std::sin(v.phase * kTwoPi) * 0.5f + std::sin(v.phase2 * kTwoPi) * 0.4f) * env * 0.45f;
            break;
        }
        case SfxId::WallBreak: {
            // Stone crumble cascade: low boom + staggered debris clatter
            float freq = lerpf(165.0f, 40.0f, u);
            v.phase += freq * dt;
            float env = std::exp(-u * 3.8f);
            float n = fastNoise(v.noiseState) * (0.46f + 0.26f * std::exp(-u * 8.5f));
            float clatter = std::sin(v.t * lerpf(420.0f, 180.0f, u) * kTwoPi) * std::exp(-u * 5.5f) * 0.22f;
            s = (std::sin(v.phase * kTwoPi) * 0.62f + clatter + n) * env * 0.74f;
            break;
        }
        case SfxId::MenuMove: {
            v.phase += 660.0f * dt;
            float env = std::exp(-u * 8.0f);
            s = std::sin(v.phase * kTwoPi) * env * 0.28f;
            break;
        }
        case SfxId::MenuSelect: {
            float freq = (u < 0.45f) ? 587.33f : 880.0f;
            v.phase += freq * dt;
            float env = std::exp(-u * 5.5f);
            s = std::sin(v.phase * kTwoPi) * env * 0.36f;
            break;
        }
        case SfxId::MenuDeny: {
            // Gentle short descending two-tone for menu denials (no noise, no heavy low-end thud)
            float freq = (u < 0.45f) ? 440.0f : 329.63f;
            v.phase += freq * dt;
            float env = std::sin(std::min(1.0f, u * 8.0f) * kPi * 0.5f) * (1.0f - u);
            s = std::sin(v.phase * kTwoPi) * env * 0.24f;
            break;
        }
        case SfxId::BashLock: {
            // Ori-style ethereal time-slow harmonic lock
            float freq = lerpf(740.0f, 370.0f, std::sqrt(u));
            v.phase += freq * dt;
            v.phase2 += (freq * 1.5f) * dt;
            float env = std::sin(u * kPi) * 0.9f;
            s = (std::sin(v.phase * kTwoPi) * 0.6f + std::sin(v.phase2 * kTwoPi) * 0.35f) * env * 0.48f;
            break;
        }
        case SfxId::BashLaunch: {
            // Explosive luminous Ori slingshot pop!
            float freq = lerpf(280.0f, 1180.0f, u * u);
            v.phase += freq * dt;
            v.phase2 += lerpf(180.0f, 70.0f, u) * dt;
            float env = std::exp(-u * 4.5f);
            float n = fastNoise(v.noiseState) * std::exp(-u * 12.0f) * 0.45f;
            s = (std::sin(v.phase * kTwoPi) * 0.55f + std::sin(v.phase2 * kTwoPi) * 0.55f + n) * env * 0.72f;
            break;
        }
        case SfxId::SpellCast: {
            // Hollow Knight Vengeful Spirit cannon burst
            float freq = lerpf(420.0f, 120.0f, u);
            v.phase += freq * dt;
            v.phase2 += (freq * 2.5f) * dt;
            float env = std::exp(-u * 3.8f);
            float n = fastNoise(v.noiseState) * std::exp(-u * 6.5f) * 0.5f;
            s = (triWave(v.phase) * 0.65f + std::sin(v.phase2 * kTwoPi) * 0.30f + n) * env * 0.72f;
            break;
        }
        case SfxId::PerfectDodge: {
            // Crisp Silksong / Shade Cloak shimmer chime
            v.phase += 1174.66f * dt;
            v.phase2 += 1760.0f * dt;
            float env = std::exp(-u * 6.0f);
            s = (std::sin(v.phase * kTwoPi) * 0.55f + std::sin(v.phase2 * kTwoPi) * 0.45f) * env * 0.52f;
            break;
        }
        case SfxId::BossStagger: {
            // Heavy cracking carapace stagger collapse
            float freq = lerpf(240.0f, 52.0f, u);
            v.phase += freq * dt;
            v.phase2 += 659.25f * dt;
            float env = std::exp(-u * 3.2f);
            float n = fastNoise(v.noiseState) * std::exp(-u * 8.0f) * 0.55f;
            s = (std::sin(v.phase * kTwoPi) * 0.75f + std::sin(v.phase2 * kTwoPi) * 0.35f + n) * env * 0.78f;
            break;
        }
        case SfxId::HarpoonCast: {
            // Silksong sharp metallic needle-thread zip!
            float freq = lerpf(1680.0f, 520.0f, u);
            v.phase += freq * dt;
            v.phase2 += 2450.0f * dt;
            float env = std::exp(-u * 6.5f);
            float n = fastNoise(v.noiseState) * std::exp(-u * 11.0f) * 0.32f;
            s = (triWave(v.phase) * 0.45f + std::sin(v.phase2 * kTwoPi) * 0.35f + n) * env * 0.56f;
            break;
        }
        case SfxId::ShriekCast: {
            // Hollow Knight Abyss Shriek — roaring harmonic ascending pillar!
            float freq = lerpf(220.0f, 920.0f, std::sqrt(u));
            v.phase += freq * dt;
            v.phase2 += (freq * 1.498f) * dt;
            float env = std::sin(std::min(1.0f, u * 3.5f) * kPi * 0.5f) * std::exp(-u * 2.4f);
            float n = fastNoise(v.noiseState) * 0.38f;
            s = (triWave(v.phase) * 0.55f + std::sin(v.phase2 * kTwoPi) * 0.45f + n) * env * 0.75f;
            break;
        }
        case SfxId::LaserBeam: {
            float freq = lerpf(640.0f, 180.0f, u);
            v.phase += freq * dt;
            v.phase2 += (freq * 2.0f) * dt;
            float env = std::exp(-u * 3.4f);
            float n = fastNoise(v.noiseState) * 0.28f;
            s = (std::sin(v.phase * kTwoPi) * 0.60f + triWave(v.phase2) * 0.35f + n) * env * 0.65f;
            break;
        }
        case SfxId::TalismanStick: {
            // Crisp paper-seal slap + Taoist bell ping!
            v.phase += 987.77f * dt;
            float env = std::exp(-u * 9.0f);
            float n = fastNoise(v.noiseState) * std::exp(-u * 18.0f) * 0.6f;
            s = (std::sin(v.phase * kTwoPi) * 0.55f + n) * env * 0.60f;
            break;
        }
        case SfxId::TalismanDetonate: {
            // Nine Sols iconic Qi Talisman detonation boom + resonant bronze bell!
            float freq = lerpf(160.0f, 38.0f, std::sqrt(u));
            v.phase += freq * dt;
            v.phase2 += 880.0f * dt;
            float env = std::exp(-u * 3.8f);
            float n = fastNoise(v.noiseState) * std::exp(-u * 9.0f) * 0.65f;
            s = (std::sin(v.phase * kTwoPi) * 0.85f + std::sin(v.phase2 * kTwoPi) * 0.35f + n) * env * 0.82f;
            break;
        }
        case SfxId::ButterflySummon: {
            // Nine Sols Mystic Nymph launch: crystalline jade chime triad + airy flutter + soft sub swell
            float root = lerpf(392.0f, 523.25f, std::sqrt(u));
            v.phase += root * dt;
            v.phase2 += (root * 1.50f) * dt;
            float chimeEnv = std::exp(-u * 2.6f) * clampf(u * 24.0f, 0.0f, 1.0f);
            float flutter = 0.72f + 0.28f * std::sin(v.t * 36.0f * kTwoPi * 0.5f);
            float bell = (std::sin(v.phase * kTwoPi) * 0.44f +
                          std::sin(v.phase2 * kTwoPi) * 0.28f +
                          std::sin(v.phase2 * 2.0f * kTwoPi) * 0.16f * std::exp(-u * 5.0f)) * flutter * chimeEnv;
            float air = fastNoise(v.noiseState) * std::sin(u * kPi) * 0.09f;
            float sub = std::sin(v.t * lerpf(110.0f, 78.0f, u) * kTwoPi) * std::exp(-u * 5.5f) * 0.26f;
            s = (bell + air + sub) * 0.62f;
            break;
        }
        case SfxId::ButterflySnap: {
            // Holographic link break: sharp pitch-drop chirp + digital static bursts + low pop
            float freq = lerpf(920.0f, 155.0f, std::sqrt(u));
            v.phase += freq * dt;
            v.phase2 += lerpf(145.0f, 46.0f, u) * dt;
            float env = std::exp(-u * 4.6f);
            float glitchGate = (std::sin(v.t * 78.0f * kTwoPi) > -0.1f) ? 1.0f : 0.28f;
            float n = fastNoise(v.noiseState) * glitchGate * std::exp(-u * 7.2f) * 0.46f;
            float chirp = triWave(v.phase) * 0.44f * env;
            float thud = std::sin(v.phase2 * kTwoPi) * std::exp(-u * 9.5f) * 0.42f;
            s = (chirp + n + thud) * 0.66f;
            break;
        }
        case SfxId::Footstep: {
            // Subtle organic soft-tap footstep with natural micro pitch variance
            float jitter = 0.90f + 0.22f * (static_cast<float>((v.noiseState >> 16) & 0xFFu) / 255.0f);
            float freq = lerpf(185.0f, 82.0f, u) * jitter;
            v.phase += freq * dt;
            float thump = std::sin(v.phase * kTwoPi) * std::exp(-u * 9.5f);
            float grit = fastNoise(v.noiseState) * std::exp(-u * 20.0f) * 0.42f;
            s = (thump * 0.62f + grit) * 0.24f;
            break;
        }
        case SfxId::Land: {
            // Cushioned grounded thud + subtle body settle + light dust brush
            float freq = lerpf(140.0f, 46.0f, std::sqrt(u));
            v.phase += freq * dt;
            float thud = std::sin(v.phase * kTwoPi) * std::exp(-u * 6.5f);
            float body = std::sin(v.t * 68.0f * kTwoPi) * std::exp(-u * 8.0f) * 0.30f;
            float dust = fastNoise(v.noiseState) * std::exp(-u * 11.0f) * 0.46f;
            s = (thud * 0.72f + body + dust) * 0.40f;
            break;
        }
        case SfxId::WallSlide: {
            // Gentle stone/bark friction rustle while sliding down a wall
            float freq = lerpf(420.0f, 290.0f, u);
            v.phase += freq * dt;
            float env = std::sin(u * kPi);
            float grit = fastNoise(v.noiseState) * 0.55f + triWave(v.phase) * 0.18f;
            s = grit * env * 0.16f;
            break;
        }
        case SfxId::EnemyDeath: {
            // Crisp Silksong-style carapace shatter + luminous spirit dissolve!
            float freq = lerpf(320.0f, 82.0f, u);
            float chime = lerpf(620.0f, 1080.0f, u);
            v.phase += freq * dt;
            v.phase2 += chime * dt;
            float crunch = fastNoise(v.noiseState) * std::exp(-u * 13.5f) * 0.65f;
            float pop = triWave(v.phase) * std::exp(-u * 6.5f) * 0.55f;
            float shimmer = std::sin(v.phase2 * kTwoPi) * std::exp(-u * 4.2f) * 0.28f;
            s = (crunch + pop + shimmer) * 0.62f;
            break;
        }
        // =====================================================================
        // PROTAGONIST FX PACK (indices 36+; appended, legacy waveforms above intact)
        // =====================================================================
        case SfxId::ClawlineCast: {
            // Crisp metallic needle launch + humming silk thread tension
            v.phase += lerpf(1650.0f, 2750.0f, std::sqrt(u)) * dt;
            v.phase2 += lerpf(3200.0f, 2050.0f, u) * dt;
            float env = std::exp(-u * 6.8f) * std::min(1.0f, u * 38.0f);
            float twang = std::sin(v.t * lerpf(240.0f, 170.0f, u) * kTwoPi) * 0.22f * std::exp(-u * 4.0f);
            float air = fastNoise(v.noiseState) * std::exp(-u * 13.0f) * 0.30f;
            s = (std::sin(v.phase * kTwoPi) * 0.46f + triWave(v.phase2) * 0.34f + twang + air) * env * 0.60f;
            break;
        }
        case SfxId::ClawlineZip: {
            // High-speed thread zip: accelerating whoosh + shimmering wire sweep
            v.phase += lerpf(420.0f, 1750.0f, u * u) * dt;
            v.phase2 += lerpf(860.0f, 2400.0f, u) * dt;
            float env = std::sin(std::min(1.0f, u * 4.0f) * kPi * 0.5f) * (1.0f - u * 0.30f) * std::exp(-u * 1.3f);
            float rip = fastNoise(v.noiseState) * (0.34f + 0.16f * std::sin(u * 9.0f * kTwoPi));
            s = (triWave(v.phase) * 0.42f + std::sin(v.phase2 * kTwoPi) * 0.20f + rip) * env * 0.54f;
            break;
        }
        case SfxId::ClawlineHook: {
            // Hook latch ping + springy upward bounce whoosh
            v.phase += lerpf(260.0f, 880.0f, std::sqrt(u)) * dt;
            float latchEnv = std::exp(-u * 12.0f) * std::min(1.0f, u * 40.0f);
            float latch = (std::sin(v.t * 1318.5f * kTwoPi) * 0.55f + std::sin(v.t * 1975.5f * kTwoPi) * 0.36f) * latchEnv;
            float whoosh = std::sin(v.phase * kTwoPi) * 0.36f * std::exp(-u * 3.4f) * std::min(1.0f, u * 14.0f);
            float air = fastNoise(v.noiseState) * std::exp(-u * 7.0f) * 0.18f;
            s = (latch + whoosh + air) * 0.62f;
            break;
        }
        case SfxId::ThreadStormCast: {
            // Whirling silk-blade storm: rotating flutter + dual rising sweeps
            float spin = lerpf(560.0f, 1620.0f, std::sqrt(u));
            v.phase += spin * dt;
            v.phase2 += (spin * 1.52f) * dt;
            float whirl = 0.62f + 0.38f * std::sin(v.t * 26.0f * kTwoPi);
            float env = std::min(1.0f, u * 10.0f) * std::exp(-u * 2.6f);
            float blade = fastNoise(v.noiseState) * whirl * 0.28f;
            s = (triWave(v.phase) * 0.36f + std::sin(v.phase2 * kTwoPi) * 0.24f + blade) * env * whirl * 0.58f;
            break;
        }
        case SfxId::CrossStitchCast: {
            // Triple taut silk strings plucked in rapid arpeggio
            float chord = (u < 0.33f) ? 587.33f : ((u < 0.66f) ? 783.99f : 1174.66f);
            float localU = (u * 3.0f) - std::floor(u * 3.0f);
            v.phase += chord * dt;
            v.phase2 += (chord * 2.0f) * dt;
            float pluck = std::exp(-localU * 7.0f) * std::min(1.0f, localU * 28.0f);
            float rip = fastNoise(v.noiseState) * std::exp(-u * 8.0f) * 0.22f;
            s = (std::sin(v.phase * kTwoPi) * 0.48f + triWave(v.phase2) * 0.24f + rip) * pluck * 0.58f;
            break;
        }
        case SfxId::CrossStitchCut: {
            // Razor-thin silk line slice
            v.phase += lerpf(2200.0f, 520.0f, u * u) * dt;
            float env = std::exp(-u * 7.5f) * std::min(1.0f, u * 34.0f);
            float n = fastNoise(v.noiseState) * std::exp(-u * 15.0f) * 0.36f;
            s = (std::sin(v.phase * kTwoPi) * 0.50f + triWave(v.phase * 1.5f) * 0.24f + n) * env * 0.52f;
            break;
        }
        case SfxId::SilkStepCast: {
            // Airy swift-step: feathery flutter + light crystalline rise
            float freq = lerpf(660.0f, 1320.0f, std::sqrt(u));
            v.phase += freq * dt;
            v.phase2 += (freq * 1.5f) * dt;
            float env = std::exp(-u * 4.6f) * std::min(1.0f, u * 26.0f);
            float flutter = 0.76f + 0.24f * std::sin(v.t * 38.0f * kTwoPi);
            float air = fastNoise(v.noiseState) * 0.16f * std::sin(u * kPi);
            s = (std::sin(v.phase * kTwoPi) * 0.44f + std::sin(v.phase2 * kTwoPi) * 0.28f + air) * env * flutter * 0.54f;
            break;
        }
        case SfxId::SilkSnareCast: {
            // Snare deployment: soft jade bell drop + low silk-net hum
            v.phase += 523.25f * dt;
            v.phase2 += 783.99f * dt;
            float env = std::exp(-u * 4.8f) * std::min(1.0f, u * 20.0f);
            float hum = std::sin(v.t * 130.81f * kTwoPi) * 0.26f * std::sin(u * kPi);
            float air = fastNoise(v.noiseState) * std::exp(-u * 9.0f) * 0.12f;
            s = (std::sin(v.phase * kTwoPi) * 0.44f + std::sin(v.phase2 * kTwoPi) * 0.30f + hum + air) * env * 0.56f;
            break;
        }
        case SfxId::SilkSnareCatch: {
            // Trap springing shut: tight silk cinch snap + resonant ping
            v.phase += lerpf(988.0f, 1318.5f, u) * dt;
            float snapEnv = std::exp(-u * 11.0f) * std::min(1.0f, u * 44.0f);
            float snap = std::sin(v.phase * kTwoPi) * 0.46f * snapEnv;
            float cinch = fastNoise(v.noiseState) * std::exp(-u * 16.0f) * 0.40f;
            float thud = std::sin(v.t * lerpf(150.0f, 74.0f, u) * kTwoPi) * std::exp(-u * 7.5f) * 0.42f;
            float shimmer = std::sin(v.t * 1975.5f * kTwoPi) * std::exp(-u * 9.5f) * 0.16f;
            s = (snap + cinch + thud + shimmer) * 0.66f;
            break;
        }
        case SfxId::PhantomFlurryCast: {
            // Shadow-flurry opener: staccato multi-slash air cuts
            float gate = 0.50f + 0.50f * std::sin(v.t * 32.0f * kTwoPi);
            v.phase += lerpf(1400.0f, 420.0f, u) * dt;
            float env = std::exp(-u * 3.2f) * std::min(1.0f, u * 24.0f);
            float rip = fastNoise(v.noiseState) * (0.36f + 0.16f * gate);
            s = (triWave(v.phase) * 0.36f + std::sin(v.phase * 2.0f * kTwoPi) * 0.18f + rip) * env * (0.62f + 0.38f * gate) * 0.54f;
            break;
        }
        case SfxId::TaiChiParryCast: {
            // Taiji parry stance: jade chime + gentle wooden knock
            float knock = std::sin(v.t * 220.0f * kTwoPi) * std::exp(-u * 18.0f) * 0.34f;
            float chimeEnv = std::exp(-u * 5.2f) * std::min(1.0f, u * 26.0f);
            float chime = (std::sin(v.t * 659.25f * kTwoPi) * 0.42f + std::sin(v.t * 987.77f * kTwoPi) * 0.34f) * chimeEnv;
            s = (knock + chime) * 0.58f;
            break;
        }
        case SfxId::UnboundedCounterCast: {
            // Unbounded counter: deep qi burst + bronze bell resonance
            v.phase += lerpf(170.0f, 36.0f, std::sqrt(u)) * dt;
            v.phase2 += 784.0f * dt;
            float boom = std::sin(v.phase * kTwoPi) * 0.86f * std::exp(-u * 3.6f);
            float bell = (std::sin(v.phase2 * kTwoPi) * 0.34f + std::sin(v.phase2 * 1.5f * kTwoPi) * 0.22f) *
                         std::exp(-u * 4.2f) * std::min(1.0f, u * 16.0f);
            float n = fastNoise(v.noiseState) * std::exp(-u * 8.5f) * 0.48f;
            s = (boom + bell + n) * 0.80f;
            break;
        }
        case SfxId::VajraAegisCast: {
            // Vajra golden bell shield rise: singing-bowl chord with slow shimmer swell
            float env = std::min(1.0f, u * 14.0f) * std::exp(-u * 2.3f);
            float beat = 0.82f + 0.18f * std::sin(v.t * 5.2f * kTwoPi);
            float bowl = std::sin(v.t * 392.0f * kTwoPi) * 0.46f +
                         std::sin(v.t * 784.0f * kTwoPi) * 0.28f +
                         std::sin(v.t * 1174.66f * kTwoPi) * 0.16f * std::exp(-u * 4.0f);
            float rise = std::sin(v.t * lerpf(150.0f, 320.0f, u) * kTwoPi) * 0.18f * std::exp(-u * 2.0f);
            s = (bowl * beat + rise) * env * 0.56f;
            break;
        }
        case SfxId::MountainBreakerWindup: {
            // Mountain breaker windup: rising low seismic rumble
            v.phase += lerpf(58.0f, 168.0f, u * u) * dt;
            float env = std::min(1.0f, u * 5.0f) * std::exp(-u * 1.1f);
            float n = fastNoise(v.noiseState) * (0.30f + 0.16f * std::sin(v.t * 22.0f * kTwoPi));
            s = (triWave(v.phase) * 0.58f + n) * env * 0.60f;
            break;
        }
        case SfxId::MountainBreakerQuake: {
            // Mountain breaker impact: sub drop + amber bell crack + stone debris aftershock
            v.phase += lerpf(138.0f, 27.0f, std::sqrt(u)) * dt;
            v.phase2 += 440.0f * dt;
            float boom = std::sin(v.phase * kTwoPi) * 0.82f * std::exp(-u * 4.0f);
            float bell = (std::sin(v.phase2 * kTwoPi) * 0.34f + std::sin(v.phase2 * 1.5f * kTwoPi) * 0.18f) * std::exp(-u * 5.5f);
            float debris = fastNoise(v.noiseState) * std::exp(-u * 6.5f) * 0.52f;
            float aftershock = std::sin(v.t * 52.0f * kTwoPi) * 0.30f * std::exp(-u * 3.2f);
            s = (boom + bell + debris + aftershock) * 0.86f;
            break;
        }
        case SfxId::AstralBashLock: {
            // Ori-style time-slow baton lock: crystalline fifth chime with soft halo
            float freq = lerpf(740.0f, 1108.73f, std::sqrt(u));
            v.phase += freq * dt;
            v.phase2 += (freq * 1.5f) * dt;
            float env = std::sin(u * kPi) * 0.92f;
            float halo = std::sin(v.t * 185.0f * kTwoPi) * 0.16f;
            s = (std::sin(v.phase * kTwoPi) * 0.54f + std::sin(v.phase2 * kTwoPi) * 0.36f + halo) * env * 0.52f;
            break;
        }
        case SfxId::SpiritBeamCast: {
            // Vengeful spirit wail: ghostly descending cry + luminous cannon burst
            float freq = lerpf(560.0f, 130.0f, u * u);
            v.phase += freq * dt;
            v.phase2 += (freq * 2.02f) * dt;
            float env = std::exp(-u * 3.4f) * std::min(1.0f, u * 18.0f);
            float wail = std::sin(v.phase2 * kTwoPi) * 0.30f * (0.72f + 0.28f * std::sin(v.t * 27.0f * kTwoPi));
            float n = fastNoise(v.noiseState) * std::exp(-u * 7.0f) * 0.42f;
            s = (triWave(v.phase) * 0.56f + wail + n) * env * 0.66f;
            break;
        }
        case SfxId::AbyssShriekCast: {
            // Abyss shriek: rising multi-harmonic roar pillar with dark vibrato + air blast
            float freq = lerpf(185.0f, 880.0f, std::sqrt(u));
            v.phase += freq * dt;
            v.phase2 += (freq * 1.498f) * dt;
            float env = std::sin(std::min(1.0f, u * 4.2f) * kPi * 0.5f) * std::exp(-u * 2.1f);
            float growl = 0.80f + 0.20f * std::sin(v.t * 44.0f * kTwoPi);
            float n = fastNoise(v.noiseState) * 0.34f;
            s = (triWave(v.phase) * 0.50f + std::sin(v.phase2 * kTwoPi) * 0.40f +
                 std::sin(v.phase * 2.0f * kTwoPi) * 0.14f + n) * env * growl * 0.74f;
            break;
        }
        case SfxId::SpiritSentryCast: {
            // Sentry crystal deploy: quick three-note hover chime + sparkle tail
            float note = (u < 0.30f) ? 523.25f : ((u < 0.60f) ? 783.99f : 1046.5f);
            float localU = (u < 0.30f) ? (u / 0.30f) : ((u < 0.60f) ? ((u - 0.30f) / 0.30f) : ((u - 0.60f) / 0.40f));
            v.phase += note * dt;
            v.phase2 += (note * 2.0f) * dt;
            float env = std::exp(-localU * 4.2f) * std::min(1.0f, localU * 26.0f) * std::exp(-u * 1.2f);
            float spark = fastNoise(v.noiseState) * std::exp(-u * 10.0f) * 0.10f;
            s = (std::sin(v.phase * kTwoPi) * 0.46f + std::sin(v.phase2 * kTwoPi) * 0.20f + spark) * env * 0.54f;
            break;
        }
        case SfxId::SpiritSentryShot: {
            // Spirit sentry light-bolt chirp
            float freq = lerpf(1280.0f, 680.0f, u);
            v.phase += freq * dt;
            v.phase2 += (freq * 2.0f) * dt;
            float env = std::exp(-u * 9.0f) * std::min(1.0f, u * 30.0f);
            s = (std::sin(v.phase * kTwoPi) * 0.50f + std::sin(v.phase2 * kTwoPi) * 0.22f) * env * 0.44f;
            break;
        }
        case SfxId::BlinkArrowCast: {
            // Blink arrow release: bowstring snap + bright arrow whistle
            v.phase2 += lerpf(220.0f, 96.0f, u) * dt;
            float snapEnv = std::exp(-u * 16.0f) * std::min(1.0f, u * 44.0f);
            float snap = (triWave(v.phase2) * 0.38f + std::sin(v.t * 1680.0f * kTwoPi) * 0.26f) * snapEnv;
            v.phase += lerpf(1320.0f, 2250.0f, std::sqrt(u)) * dt;
            float whistle = std::sin(v.phase * kTwoPi) * 0.32f * std::exp(-u * 5.4f) * std::min(1.0f, u * 16.0f);
            float air = fastNoise(v.noiseState) * std::exp(-u * 10.0f) * 0.20f;
            s = (snap + whistle + air) * 0.58f;
            break;
        }
        case SfxId::BlinkArrowWarp: {
            // Blink warp: collapsing air swish + crystalline arrival shimmer
            v.phase += lerpf(1600.0f, 280.0f, u) * dt;
            v.phase2 += lerpf(360.0f, 980.0f, u) * dt;
            float env = std::min(1.0f, u * 16.0f) * std::exp(-u * 3.4f);
            float swish = triWave(v.phase) * 0.38f;
            float arrival = std::sin(v.phase2 * kTwoPi) * 0.34f * std::min(1.0f, std::max(0.0f, (u - 0.18f) * 4.0f));
            float air = fastNoise(v.noiseState) * std::exp(-u * 7.5f) * 0.30f;
            s = (swish + arrival + air) * env * 0.58f;
            break;
        }
        case SfxId::StarfallNovaCast: {
            // Starfall invocation: ascending celestial harp arpeggio + shimmering halo
            float chord = (u < 0.25f) ? 440.0f : ((u < 0.50f) ? 587.33f : ((u < 0.75f) ? 880.0f : 1174.66f));
            float localU = (u * 4.0f) - std::floor(u * 4.0f);
            v.phase += chord * dt;
            v.phase2 += (chord * 2.0f) * dt;
            float env = (std::exp(-localU * 3.6f) * std::min(1.0f, localU * 20.0f)) * (0.75f + 0.25f * u);
            float halo = std::sin(v.t * 220.0f * kTwoPi) * 0.14f + fastNoise(v.noiseState) * 0.08f;
            s = (std::sin(v.phase * kTwoPi) * 0.46f + std::sin(v.phase2 * kTwoPi) * 0.26f + halo) * env * 0.56f;
            break;
        }
        case SfxId::StarfallNovaImpact: {
            // Starfall beam impact: bright meteor bell + mid thump + sparkle burst
            v.phase += 1046.5f * dt;
            v.phase2 += lerpf(195.0f, 58.0f, u) * dt;
            float env = std::exp(-u * 4.6f) * std::min(1.0f, u * 36.0f);
            float bell = (std::sin(v.phase * kTwoPi) * 0.38f + std::sin(v.phase * 1.5f * kTwoPi) * 0.22f) * std::exp(-u * 6.0f);
            float thump = std::sin(v.phase2 * kTwoPi) * 0.52f * std::exp(-u * 5.0f);
            float spark = fastNoise(v.noiseState) * std::exp(-u * 9.0f) * 0.34f;
            s = (bell + thump + spark) * env * 0.72f;
            break;
        }
    }
    return s * v.gain;
}

aaudio_data_callback_result_t AudioEngine::onAudioReady(float* out, int32_t numFrames) {
    // Drain SFX queue
    uint32_t tail = qTail_.load(std::memory_order_relaxed);
    uint32_t head = qHead_.load(std::memory_order_acquire);
    while (tail != head) {
        spawnVoice(queue_[tail]);
        tail = (tail + 1) % kQueueSize;
    }
    qTail_.store(tail, std::memory_order_release);

    const float dt = 1.0f / static_cast<float>(sampleRate_);
    const float sfxGain = sfxVol_.load(std::memory_order_relaxed);
    const float bgmGain = bgmVol_.load(std::memory_order_relaxed);
    const auto mood = static_cast<MusicMood>(mood_.load(std::memory_order_relaxed));

    // Scales for procedural Ori-like glowing ambient music (D minor / F major pentatonic & Dorian)
    static constexpr float kForestNotes[8]  = {293.66f, 349.23f, 440.00f, 523.25f, 587.33f, 659.25f, 698.46f, 880.00f};
    static constexpr float kFungalNotes[8]  = {261.63f, 311.13f, 392.00f, 466.16f, 523.25f, 622.25f, 783.99f, 587.33f};
    static constexpr float kCrystalNotes[8] = {329.63f, 392.00f, 493.88f, 587.33f, 659.25f, 783.99f, 987.77f, 1174.66f};
    static constexpr float kBossNotes[8]    = {146.83f, 174.61f, 220.00f, 233.08f, 293.66f, 349.23f, 440.00f, 466.16f};
    static constexpr float kDuelNotes[8]    = {329.63f, 392.00f, 440.00f, 493.88f, 587.33f, 659.25f, 783.99f, 987.77f};
    static constexpr float kRadiantNotes[8] = {392.00f, 440.00f, 523.25f, 587.33f, 659.25f, 783.99f, 880.00f, 1046.50f};

    const float* scale = kForestNotes;
    float baseRoot = 73.42f;
    double stepInterval = 0.56;
    bool intenseBoss = (mood == MusicMood::Boss || mood == MusicMood::DuelBoss || mood == MusicMood::RadiantBoss);
    if (mood == MusicMood::Fungal)      { scale = kFungalNotes;  baseRoot = 65.41f;  stepInterval = 0.64; }
    if (mood == MusicMood::Crystal)     { scale = kCrystalNotes; baseRoot = 82.41f;  stepInterval = 0.48; }
    if (mood == MusicMood::Abyss)       { scale = kBossNotes;    baseRoot = 55.00f;  stepInterval = 0.72; }
    if (mood == MusicMood::Astral)      { scale = kRadiantNotes; baseRoot = 98.00f;  stepInterval = 0.44; }
    if (mood == MusicMood::Boss)        { scale = kBossNotes;    baseRoot = 73.42f;  stepInterval = 0.21; }
    if (mood == MusicMood::DuelBoss)    { scale = kDuelNotes;    baseRoot = 82.41f;  stepInterval = 0.165; }
    if (mood == MusicMood::RadiantBoss) { scale = kRadiantNotes; baseRoot = 110.00f; stepInterval = 0.19; }
    if (mood == MusicMood::Victory)     { scale = kRadiantNotes; baseRoot = 110.00f; stepInterval = 0.40; }

    for (int32_t i = 0; i < numFrames; ++i) {
        bgmTime_ += dt;
        if (bgmTime_ >= nextNoteTime_) {
            nextNoteTime_ = bgmTime_ + stepInterval;
            noteStep_++;
            bgmRng_ ^= bgmRng_ << 13; bgmRng_ ^= bgmRng_ >> 17; bgmRng_ ^= bgmRng_ << 5;
            if (intenseBoss) {
                static constexpr int bossPat[8]    = {0, 2, 3, 2, 4, 3, 5, 2};
                static constexpr int duelPat[8]    = {0, 3, 5, 4, 6, 5, 7, 3};
                static constexpr int radiantPat[8] = {0, 2, 4, 6, 7, 5, 6, 4};
                const int* pat = (mood == MusicMood::DuelBoss) ? duelPat
                               : (mood == MusicMood::RadiantBoss ? radiantPat : bossPat);
                float mult = (mood == MusicMood::Boss) ? 2.0f : 1.0f;
                harpFreq_ = scale[pat[noteStep_ & 7]] * mult;
                harpEnv_ = 0.88f;
                if ((noteStep_ & 1) == 0) {
                    bassFreq_ = (noteStep_ & 4) ? baseRoot * 1.189f : baseRoot;
                    bassEnv_ = 0.95f;
                }
            } else {
                // Gentle shimmering arpeggio with occasional pauses
                if ((bgmRng_ % 5) != 0) {
                    harpFreq_ = scale[bgmRng_ & 7];
                    harpEnv_ = 0.75f;
                }
                if ((noteStep_ % 8) == 0) {
                    bassFreq_ = baseRoot;
                    bassEnv_ = 0.55f;
                }
            }
        }

        // Pad + shimmering harp + gentle pulse bass
        padPhase1_ += baseRoot * dt;
        padPhase2_ += (baseRoot * 1.5f) * dt;
        padPhase3_ += (baseRoot * 2.003f) * dt;
        if (padPhase1_ > 1.0f) padPhase1_ -= 1.0f;
        if (padPhase2_ > 1.0f) padPhase2_ -= 1.0f;
        if (padPhase3_ > 1.0f) padPhase3_ -= 1.0f;

        harpPhase_ += harpFreq_ * dt;
        if (harpPhase_ > 1.0f) harpPhase_ -= 1.0f;
        harpEnv_ *= intenseBoss ? 0.99978f : 0.99991f;

        bassPhase_ += bassFreq_ * dt;
        if (bassPhase_ > 1.0f) bassPhase_ -= 1.0f;
        bassEnv_ *= intenseBoss ? 0.99970f : 0.99993f;

        float breath = 0.65f + 0.35f * std::sin(static_cast<float>(bgmTime_) * 0.45f);
        float pad = (std::sin(padPhase1_ * kTwoPi) * 0.45f +
                     std::sin(padPhase2_ * kTwoPi) * 0.30f +
                     std::sin(padPhase3_ * kTwoPi) * 0.25f) * 0.14f * breath;
        float harp = (std::sin(harpPhase_ * kTwoPi) * 0.75f +
                      std::sin(harpPhase_ * kTwoPi * 2.0f) * 0.20f) * harpEnv_ * 0.15f;
        float bass = (intenseBoss ? triWave(bassPhase_) : std::sin(bassPhase_ * kTwoPi)) *
                     bassEnv_ * (intenseBoss ? 0.22f : 0.12f);

        float stereoSpread = std::sin(static_cast<float>(bgmTime_) * 0.8f) * 0.25f;
        float bgmL = (pad + bass + harp * (1.0f - stereoSpread)) * bgmGain;
        float bgmR = (pad + bass + harp * (1.0f + stereoSpread)) * bgmGain;

        float sfxL = 0.0f, sfxR = 0.0f;
        for (auto& v : voices_) {
            if (!v.active) continue;
            float sample = renderVoice(v, dt) * sfxGain;
            sfxL += sample * (1.0f - std::max(0.0f, v.pan));
            sfxR += sample * (1.0f + std::min(0.0f, v.pan));
        }

        // Soft limiter tanh so mix never harshly clips
        float mixL = std::tanh(bgmL + sfxL);
        float mixR = std::tanh(bgmR + sfxR);

        if (channelCount_ >= 2) {
            out[i * channelCount_ + 0] = mixL;
            out[i * channelCount_ + 1] = mixR;
        } else {
            out[i] = 0.5f * (mixL + mixR);
        }
    }

    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

} // namespace gd
