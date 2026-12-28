#pragma once

#include <string>
#include <vector>
#include <cstdint>

namespace gd {

enum class HapticPattern : int {
    ParrySnap = 0,     // Crisp double-tap metallic clang
    SlamHeavy,         // Thunderous impact + low aftershock
    WallBreak,         // Crumbling stone triple-burst
    AbilityUnlock,     // Ori-style absorb ramp-up -> triumphant boom
    HealPulse,         // Subtle double heartbeat during Bind
    HealComplete,      // Warm blossoming release
    SprintStart,       // Snappy Swift-Step boost kick
    BossStagger,       // Cracking carapace collapse
    ReviveBurst        // Shattering bead life-save surge
};

void platformTriggerHaptics(int durationMs, int amplitude);
void platformTriggerHapticPattern(HapticPattern pattern);
void platformSetTargetFps(int fps);
bool platformRasterizeText(const std::string& utf8, float fontSizePx, bool bold,
                           int& outWidth, int& outHeight, std::vector<uint8_t>& outRgba);
bool platformLoadAssetRgba(const std::string& assetPath,
                           int& outWidth, int& outHeight, std::vector<uint8_t>& outRgba);

} // namespace gd
