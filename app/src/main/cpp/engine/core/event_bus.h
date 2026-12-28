#pragma once

#include "../../math_types.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace gd {

// =========================================================================
// LIGHTWEIGHT DOMAIN EVENT BUS (Zero per-frame allocation, Silksong-clean!)
// Decouples gameplay simulation from audio, haptics, camera kick, VFX & HUD.
// =========================================================================
enum class EventKind : uint8_t {
    HitLanded = 0,
    ParrySuccess,
    PlayerHurt,
    EnemyKilled,
    TileBroken,
    LeverActivated,
    ArenaStarted,
    ArenaCleared,
    RoomEntered,
    MapCartographyUpdated
};

struct GameEvent {
    EventKind kind = EventKind::HitLanded;
    Vec2 pos{0.0f, 0.0f};
    Vec2 dir{0.0f, 0.0f};
    int value = 0;
    bool heavy = false;
    std::string tag;
};

class EventBus {
public:
    using Handler = std::function<void(const GameEvent&)>;

    void clear() { handlers_.clear(); }

    void subscribe(EventKind kind, Handler fn) {
        handlers_.push_back({kind, std::move(fn)});
    }

    void emit(const GameEvent& ev) const {
        for (const auto& entry : handlers_) {
            if (entry.kind == ev.kind && entry.fn) {
                entry.fn(ev);
            }
        }
    }

private:
    struct Sub {
        EventKind kind;
        Handler fn;
    };
    std::vector<Sub> handlers_;
};

} // namespace gd
