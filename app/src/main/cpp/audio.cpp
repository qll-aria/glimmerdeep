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
        case SfxId::Slash:      slot->duration = 0.13f; break;
        case SfxId::Hit:        slot->duration = 0.14f; break;
        case SfxId::PogoClang:  slot->duration = 0.24f; break;
        case SfxId::Jump:       slot->duration = 0.15f; break;
        case SfxId::DoubleJump: slot->duration = 0.24f; break;
        case SfxId::WallJump:   slot->duration = 0.14f; break;
        case SfxId::Dash:       slot->duration = 0.20f; break;
        case SfxId::SlamWhoosh: slot->duration = 0.22f; break;
        case SfxId::SlamImpact: slot->duration = 0.48f; break;
        case SfxId::HealTick:   slot->duration = 0.12f; break;
        case SfxId::HealDone:   slot->duration = 0.55f; break;
        case SfxId::Hurt:       slot->duration = 0.30f; break;
        case SfxId::Parry:      slot->duration = 0.36f; break;
        case SfxId::Unlock:     slot->duration = 1.15f; break;
        case SfxId::BossRoar:   slot->duration = 0.80f; break;
        case SfxId::ShrineSave: slot->duration = 0.65f; break;
        case SfxId::WallBreak:  slot->duration = 0.42f; break;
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
        case SfxId::Land:             slot->duration = 0.115f; break;
        case SfxId::WallSlide:        slot->duration = 0.14f; break;
        case SfxId::EnemyDeath:       slot->duration = 0.28f; break;
        case SfxId::MenuDeny:         slot->duration = 0.10f; break;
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
            float freq = lerpf(880.0f, 240.0f, u * u);
            v.phase += freq * dt;
            float env = std::sin(u * kPi) * (1.0f - u * 0.5f);
            float n = fastNoise(v.noiseState) * 0.35f;
            s = (triWave(v.phase) * 0.45f + n) * env * 0.48f;
            break;
        }
        case SfxId::Hit: {
            float freq = lerpf(210.0f, 65.0f, u);
            v.phase += freq * dt;
            float env = std::exp(-u * 6.0f);
            float n = fastNoise(v.noiseState) * std::exp(-u * 14.0f) * 0.65f;
            s = (std::sin(v.phase * kTwoPi) * 0.8f + n) * env * 0.68f;
            break;
        }
        case SfxId::PogoClang: {
            v.phase += 1520.0f * dt;
            v.phase2 += 2290.0f * dt;
            float env = std::exp(-u * 7.5f);
            s = (std::sin(v.phase * kTwoPi) * 0.6f + std::sin(v.phase2 * kTwoPi) * 0.45f) * env * 0.55f;
            break;
        }
        case SfxId::Jump: {
            float freq = lerpf(250.0f, 610.0f, std::sqrt(u));
            v.phase += freq * dt;
            float env = (1.0f - u) * std::min(1.0f, u * 12.0f);
            s = (std::sin(v.phase * kTwoPi) * 0.65f + triWave(v.phase * 2.0f) * 0.2f) * env * 0.34f;
            break;
        }
        case SfxId::DoubleJump: {
            float freq = (u < 0.4f) ? 587.33f : 880.0f;
            v.phase += freq * dt;
            v.phase2 += (freq * 1.5f) * dt;
            float env = std::exp(-u * 4.5f);
            s = (std::sin(v.phase * kTwoPi) * 0.55f + std::sin(v.phase2 * kTwoPi) * 0.35f) * env * 0.42f;
            break;
        }
        case SfxId::WallJump: {
            float freq = lerpf(320.0f, 700.0f, u);
            v.phase += freq * dt;
            float env = std::exp(-u * 6.0f);
            s = (triWave(v.phase) * 0.5f + fastNoise(v.noiseState) * 0.22f) * env * 0.36f;
            break;
        }
        case SfxId::Dash: {
            float freq = lerpf(520.0f, 110.0f, u);
            v.phase += freq * dt;
            float env = std::sin(std::min(1.0f, u * 2.0f) * kPi * 0.5f) * (1.0f - u);
            float n = fastNoise(v.noiseState) * 0.42f;
            s = (std::sin(v.phase * kTwoPi) * 0.4f + n) * env * 0.52f;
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
            v.phase += 440.0f * dt;
            float env = std::sin(u * kPi);
            s = std::sin(v.phase * kTwoPi) * env * 0.20f;
            break;
        }
        case SfxId::HealDone: {
            v.phase += 587.33f * dt;
            v.phase2 += 880.0f * dt;
            float env = std::exp(-u * 3.5f) * std::min(1.0f, u * 10.0f);
            s = (std::sin(v.phase * kTwoPi) * 0.55f + std::sin(v.phase2 * kTwoPi) * 0.45f) * env * 0.48f;
            break;
        }
        case SfxId::Hurt: {
            float freq = lerpf(190.0f, 55.0f, u);
            v.phase += freq * dt;
            float env = std::exp(-u * 5.0f);
            float n = fastNoise(v.noiseState) * 0.5f;
            s = (triWave(v.phase) * 0.7f + n) * env * 0.65f;
            break;
        }
        case SfxId::Parry: {
            v.phase += 1046.5f * dt;
            v.phase2 += 1567.98f * dt;
            float env = std::exp(-u * 4.8f);
            s = (std::sin(v.phase * kTwoPi) * 0.6f + std::sin(v.phase2 * kTwoPi) * 0.5f) * env * 0.65f;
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
            float freq = lerpf(160.0f, 42.0f, u);
            v.phase += freq * dt;
            float env = std::exp(-u * 4.5f);
            float n = fastNoise(v.noiseState) * 0.6f;
            s = (std::sin(v.phase * kTwoPi) * 0.65f + n) * env * 0.70f;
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
            // Cushioned grounded thud + light stone/grass brush
            float freq = lerpf(135.0f, 48.0f, std::sqrt(u));
            v.phase += freq * dt;
            float thud = std::sin(v.phase * kTwoPi) * std::exp(-u * 7.0f);
            float dust = fastNoise(v.noiseState) * std::exp(-u * 13.0f) * 0.48f;
            s = (thud * 0.78f + dust) * 0.38f;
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
