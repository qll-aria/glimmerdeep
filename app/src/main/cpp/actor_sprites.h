#pragma once
// Boss sprite atlas UV table for assets/textures/actors_atlas.png (1952x1376 RGBA, Boss-only).

namespace gd {

enum class ActorSpriteId : int {
    BossBlighthorn = 0,
    BossVespera = 1,
    BossSolaria = 2,
    Count
};

struct ActorSpriteRect {
    float u0, v0, u1, v1;
    float aspect;   // width / height
    float anchorX;  // normalized visual body center X (0..1)
    float footY;    // normalized ground line Y (0..1)
};

inline const ActorSpriteRect& getActorSpriteRect(ActorSpriteId id) {
    static constexpr ActorSpriteRect kRects[static_cast<int>(ActorSpriteId::Count)] = {
        {0.483863f, 0.011991f, 0.985400f, 0.515625f, 1.41210f, 0.5735f, 0.9424f}, // BossBlighthorn
        {0.483863f, 0.529433f, 0.933658f, 0.988735f, 1.38801f, 0.6614f, 0.9243f}, // BossVespera
        {0.008453f, 0.011991f, 0.470543f, 0.679869f, 0.98261f, 0.5000f, 0.9293f}, // BossSolaria
    };
    int idx = static_cast<int>(id);
    if (idx < 0 || idx >= static_cast<int>(ActorSpriteId::Count)) idx = 0;
    return kRects[idx];
}

} // namespace gd
