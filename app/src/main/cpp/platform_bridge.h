#pragma once

#include <string>
#include <vector>
#include <cstdint>

namespace gd {

enum class HapticPattern : int {
    // Legacy shared patterns 0..8 — indices locked (used by menus, bosses, heal, wall break, etc.)
    ParrySnap = 0,        // Crisp double-tap metallic clang
    SlamHeavy,            // Thunderous impact + low aftershock
    WallBreak,            // Crumbling stone triple-burst
    AbilityUnlock,        // Ori-style absorb ramp-up -> triumphant boom
    HealPulse,            // Subtle double heartbeat during Bind
    HealComplete,         // Warm blossoming release
    SprintStart,          // Snappy Swift-Step boost kick
    BossStagger,          // Cracking carapace collapse
    ReviveBurst,          // Shattering bead life-save surge

    // Protagonist action / 18-skill tactile pack (appended after 8; explicit IDs mirror MainActivity.kt)
    SlashSwing = 9,       // Light crisp blade air-cut
    SlashImpact = 10,     // Standard melee hit snap
    SlashHeavyImpact = 11,// Finisher / lunge / pogo heavy hit crunch
    JumpTakeoff = 12,     // Soft ground takeoff tap
    DoubleJumpAir = 13,   // Light double-jump flick
    WallJumpKick = 14,    // Short wall-kick impulse
    DashBurst = 15,       // R2 white-wing dash burst
    LandThump = 16,       // Cushioned landing thud
    ClawlineFire = 17,    // Needle launch ping
    ClawlineZip = 18,     // Zip-line pull rip + surge
    ClawlineHook = 19,    // Hook-on-target spring bounce
    ThreadStormCast = 20, // Whirling silk blades flurry
    CrossStitchCast = 21, // Triple silk-line tension
    SilkStepCast = 22,    // Swift-step air flick
    SilkSnareCast = 23,   // Snare deploy chime
    SilkSnareCatch = 24,  // Snare catch tight snap
    TaiChiParryCast = 25, // Taiji parry stance chime
    TalismanStick = 26,   // Paper-seal slap
    TalismanDetonate = 27,// Qi talisman detonation
    LumenSlamWhoosh = 28, // Lumen slam air dive
    LumenSlamImpact = 29, // Lumen slam thunder impact
    UnboundedCounterCast = 30, // Unbounded counter shockwave
    VajraAegisCast = 31,  // Vajra bell shield rise
    MountainBreakerCast = 32,  // Mountain windup rumble
    MountainBreakerQuake = 33, // Mountain breaker shatter
    AstralBashLock = 34,  // Ori bash aim lock
    AstralBashLaunch = 35,// Ori bash slingshot launch
    SpiritBeamCast = 36,  // Vengeful spirit wail
    AbyssShriekCast = 37, // Abyss shriek pillar roar
    SpiritSentryCast = 38,// Sentry crystal deploy
    BlinkArrowCast = 39,  // Blink arrow release
    BlinkArrowWarp = 40,  // Blink arrow warp
    StarfallCast = 41,    // Starfall invocation swell
    StarfallHit = 42,     // Starfall beam strike
    HurtHit = 43,         // Player damaged heavy sting
    ButterflySummon = 44, // Origami butterfly deploy
    ButterflySnap = 45    // Butterfly link break
};

void platformTriggerHaptics(int durationMs, int amplitude);
void platformTriggerHapticPattern(HapticPattern pattern);
void platformSetTargetFps(int fps);
bool platformRasterizeText(const std::string& utf8, float fontSizePx, bool bold,
                           int& outWidth, int& outHeight, std::vector<uint8_t>& outRgba);
bool platformLoadAssetRgba(const std::string& assetPath,
                           int& outWidth, int& outHeight, std::vector<uint8_t>& outRgba);

} // namespace gd
