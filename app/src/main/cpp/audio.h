#pragma once

#include <aaudio/AAudio.h>
#include <atomic>
#include <cstdint>

namespace gd {

enum class SfxId : uint8_t {
    Slash = 0,
    Hit,
    PogoClang,
    Jump,
    DoubleJump,
    WallJump,
    Dash,
    SlamWhoosh,
    SlamImpact,
    HealTick,
    HealDone,
    Hurt,
    Parry,
    Unlock,
    BossRoar,
    ShrineSave,
    WallBreak,
    MenuMove,
    MenuSelect,
    BashLock,
    BashLaunch,
    SpellCast,
    PerfectDodge,
    BossStagger,
    HarpoonCast,
    ShriekCast,
    LaserBeam,
    TalismanStick,
    TalismanDetonate,
    ButterflySummon,
    ButterflySnap,
    Footstep,
    Land,
    WallSlide,
    EnemyDeath,
    MenuDeny, // Appended at end: preserves all legacy SFX indices (incl. Boss callbacks)

    // --- Protagonist FX pack (appended after index 35; legacy 0..35 indices stay locked) ---
    ClawlineCast,          // Silk Clawline needle launch (player exclusive)
    ClawlineZip,           // Clawline thread zip pull
    ClawlineHook,          // Clawline hook latch + upward bounce
    ThreadStormCast,       // Silk: Thread Storm opener
    CrossStitchCast,       // Silk: Cross Stitch triple-line tension
    CrossStitchCut,        // Silk: Cross Stitch line cut
    SilkStepCast,          // Silk: Swift Silk Step blink
    SilkSnareCast,         // Silk: Silk Snare deploy
    SilkSnareCatch,        // Silk: Silk Snare spring/lock
    PhantomFlurryCast,     // Silk: Phantom Flurry opener
    TaiChiParryCast,       // Aegis: Tai Chi Parry stance
    UnboundedCounterCast,  // Aegis: Unbounded Counter qi burst
    VajraAegisCast,        // Aegis: Vajra Aegis golden bell shield
    MountainBreakerWindup, // Aegis: Mountain Breaker seismic windup
    MountainBreakerQuake,  // Aegis: Mountain Breaker impact quake
    AstralBashLock,        // Astral: Ori Bash time-slow aim lock
    SpiritBeamCast,        // Astral: Vengeful Spirit ghostly burst
    AbyssShriekCast,       // Astral: Abyss Shriek ascending roar pillar
    SpiritSentryCast,      // Astral: Spirit Sentry deploy chime
    SpiritSentryShot,      // Astral: Spirit Sentry bolt fire
    BlinkArrowCast,        // Astral: Blink Arrow release
    BlinkArrowWarp,        // Astral: Blink Arrow teleport arrival
    StarfallNovaCast,      // Astral: Starfall Nova invocation
    StarfallNovaImpact     // Astral: Starfall meteor beam impact
};

enum class MusicMood : uint8_t {
    Title = 0,
    Forest,
    Fungal,
    Crystal,
    Abyss,
    Astral,
    Boss,
    DuelBoss,
    RadiantBoss,
    Victory
};

class AudioEngine {
public:
    AudioEngine() = default;
    ~AudioEngine();

    void start();
    void stop();

    void playSfx(SfxId id, float pan = 0.0f, float gain = 1.0f);
    void setMood(MusicMood mood);
    void setVolumes(float sfxVol, float bgmVol);

    aaudio_data_callback_result_t onAudioReady(float* out, int32_t numFrames);

private:
    struct Voice {
        bool active = false;
        SfxId id = SfxId::Slash;
        float t = 0.0f;
        float duration = 0.2f;
        float phase = 0.0f;
        float phase2 = 0.0f;
        float pan = 0.0f;
        float gain = 1.0f;
        uint32_t noiseState = 1234567u;
    };

    struct Cmd {
        SfxId id;
        float pan;
        float gain;
    };

    static constexpr int kMaxVoices = 24;
    static constexpr int kQueueSize = 64;

    void spawnVoice(const Cmd& cmd);
    float renderVoice(Voice& v, float dt);

    AAudioStream* stream_ = nullptr;
    int32_t sampleRate_ = 48000;
    int32_t channelCount_ = 2;

    Voice voices_[kMaxVoices];
    Cmd queue_[kQueueSize];
    std::atomic<uint32_t> qHead_{0};
    std::atomic<uint32_t> qTail_{0};

    std::atomic<uint8_t> mood_{0};
    std::atomic<float> sfxVol_{0.85f};
    std::atomic<float> bgmVol_{0.55f};

    // Generative ambient BGM state (accessed only on audio thread)
    double bgmTime_ = 0.0;
    double nextNoteTime_ = 0.2;
    int noteStep_ = 0;
    float padPhase1_ = 0.0f;
    float padPhase2_ = 0.0f;
    float padPhase3_ = 0.0f;
    float harpPhase_ = 0.0f;
    float harpFreq_ = 293.66f;
    float harpEnv_ = 0.0f;
    float bassPhase_ = 0.0f;
    float bassFreq_ = 73.42f;
    float bassEnv_ = 0.0f;
    uint32_t bgmRng_ = 0x517CC1B7u;
};

} // namespace gd
