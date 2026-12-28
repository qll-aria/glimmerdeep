#pragma once

#include "../../math_types.h"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace gd {

// =========================================================================
// UNIFIED COMBAT HIT TAGS & SILKSONG-STYLE HitInstance CONTRACT
// Inspired by Silksong HitInstance / AttackTypes / HitTaker & Nine Sols Poise.
// =========================================================================
namespace HitTag {
    constexpr uint32_t None             = 0u;
    constexpr uint32_t LightSlash       = 1u << 0;
    constexpr uint32_t HeavyMelee       = 1u << 1; // Aegis slash / Silk lunge / Combo finisher
    constexpr uint32_t Skill            = 1u << 2;
    constexpr uint32_t AerialMelee      = 1u << 3; // True aerial body melee (SkyDancer jade only!)
    constexpr uint32_t BreakShield      = 1u << 4; // Strips enemy frontal shield on contact
    constexpr uint32_t ParryReflect     = 1u << 5; // Reflected Parry / OriBash (triggers instant Boss stagger)
    constexpr uint32_t RawInternalBurst = 1u << 6; // Internal Damage overflow true damage
    constexpr uint32_t SelfDedup        = 1u << 7; // Projectiles with their own per-enemy dedup / hitCooldown
} // namespace HitTag

struct HitInstance {
    int damage = 1;
    int internalDamage = 0;
    bool crit = false;
    Vec2 knockback{0.0f, 0.0f};
    bool applyKnockback = false;
    float stunDuration = 0.0f;
    float rootDuration = 0.0f;
    uint32_t tags = HitTag::None;
    const char* suffix = "";
};

// =========================================================================
// GENERIC PERSISTENT WORLD FLAG & VARIABLE STORE (Silksong PersistentBool/Int)
// Unifies Boss defeats, room locks, levers, battle arenas, gates, and quests.
// =========================================================================
class WorldFlagStore {
public:
    void clear() {
        boolFlags_.clear();
        intVars_.clear();
    }

    bool has(const std::string& flag) const {
        return !flag.empty() && boolFlags_.find(flag) != boolFlags_.end();
    }

    void set(const std::string& flag, bool value = true) {
        if (flag.empty()) return;
        if (value) boolFlags_.insert(flag);
        else       boolFlags_.erase(flag);
    }

    int getInt(const std::string& key, int def = 0) const {
        auto it = intVars_.find(key);
        return (it != intVars_.end()) ? it->second : def;
    }

    void setInt(const std::string& key, int val) {
        if (!key.empty()) intVars_[key] = val;
    }

    const std::unordered_set<std::string>& allBoolFlags() const { return boolFlags_; }
    const std::unordered_map<std::string, int>& allIntVars() const { return intVars_; }

private:
    std::unordered_set<std::string> boolFlags_;
    std::unordered_map<std::string, int> intVars_;
};

} // namespace gd
