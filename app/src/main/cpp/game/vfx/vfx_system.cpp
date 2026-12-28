#include "vfx_system.h"
#include <algorithm>
#include <cmath>

namespace gd {

void VfxSystem::clearRoom() {
    particles.clear();
    afterimages.clear();
    shockwaves.clear();
    debris.clear();
    vfxBursts.clear();
    floatingNums.clear();
}

void VfxSystem::tickScreenTimers(float dt) {
    if (fadeAlpha > 0.0f)  fadeAlpha = std::max(0.0f, fadeAlpha - dt * 3.8f);
    if (hurtFlash > 0.0f)  hurtFlash = std::max(0.0f, hurtFlash - dt * 3.0f);
    if (shakeTimer > 0.0f) shakeTimer = std::max(0.0f, shakeTimer - dt);
}

void VfxSystem::update(float dt, const PhysicsWorld& physics, RoomData& room,
                       Vec2 playerPos, float playerHalfH, float globalTime) {
    for (auto& p : particles) {
        p.vel.y += p.gravity * dt;
        p.pos += p.vel * dt;
        p.life -= dt;
    }
    particles.erase(std::remove_if(particles.begin(), particles.end(),
        [](const Particle& p) { return p.life <= 0.0f; }), particles.end());

    for (auto& a : afterimages) a.alpha -= dt * 3.4f;
    afterimages.erase(std::remove_if(afterimages.begin(), afterimages.end(),
        [](const Afterimage& a) { return a.alpha <= 0.01f; }), afterimages.end());

    for (auto& s : shockwaves) {
        s.life -= dt;
        float t = 1.0f - clampf(s.life / s.maxLife, 0.0f, 1.0f);
        s.radius = lerpf(8.0f, s.maxRadius, 1.0f - (1.0f - t) * (1.0f - t));
    }
    shockwaves.erase(std::remove_if(shockwaves.begin(), shockwaves.end(),
        [](const Shockwave& s) { return s.life <= 0.0f; }), shockwaves.end());

    for (auto& vb : vfxBursts) vb.life -= dt;
    vfxBursts.erase(std::remove_if(vfxBursts.begin(), vfxBursts.end(),
        [](const WorldVfxBurst& v) { return v.life <= 0.0f; }), vfxBursts.end());

    for (auto& d : debris) {
        d.life -= dt;
        BounceBody bb;
        bb.pos = d.pos;
        bb.vel = d.vel;
        bb.halfW = d.w * 0.45f;
        bb.halfH = d.h * 0.5f;
        bb.rot = d.rot;
        bb.rotVel = d.rotVel;
        physics.stepBounceBody(bb, dt, CollisionLayer::kDebrisSolid);
        d.pos = bb.pos;
        d.vel = bb.vel;
        d.rot = bb.rot;
        d.rotVel = bb.rotVel;
    }
    debris.erase(std::remove_if(debris.begin(), debris.end(),
        [](const DebrisChunk& d) { return d.life <= 0.0f; }), debris.end());

    for (auto& fn : floatingNums) {
        fn.pos += fn.vel * dt;
        fn.vel.y *= 0.94f;
        fn.life -= dt;
    }
    floatingNums.erase(std::remove_if(floatingNums.begin(), floatingNums.end(),
        [](const FloatingNumber& f) { return f.life <= 0.0f; }), floatingNums.end());

    float rw = std::max(kVirtualW, room.widthPx());
    float rh = std::max(kVirtualH, room.heightPx());
    for (auto& m : room.motes) {
        m.x += (m.speedX + std::sin(globalTime * 1.1f + m.phase) * 9.0f) * dt;
        m.y += m.speedY * dt;
        if (m.x < 0.0f) m.x += rw;
        if (m.x > rw)   m.x -= rw;
        if (m.y < 0.0f) m.y += rh;
        if (m.y > rh)   m.y -= rh;
    }
    for (auto& g : room.grass) {
        float dx = playerPos.x - g.x;
        float dy = (playerPos.y + playerHalfH * 0.9f) - g.y;
        if (std::fabs(dx) < 28.0f && std::fabs(dy) < 28.0f) {
            g.bend = lerpf(g.bend, (dx >= 0.0f ? -1.0f : 1.0f) * (1.0f - std::fabs(dx) / 28.0f) * 9.5f, dt * 16.0f);
            g.glowBoost = std::min(1.0f, g.glowBoost + dt * 7.0f);
        } else {
            g.bend = lerpf(g.bend, std::sin(globalTime * 2.2f + g.phase) * 2.2f, dt * 6.0f);
            g.glowBoost = std::max(0.0f, g.glowBoost - dt * 1.8f);
        }
    }
}

void VfxSystem::spawnParticle(Vec2 pos, Vec2 vel, float size, float life, Color col, float grav) {
    if (particles.size() > 460) return;
    particles.push_back({pos, vel, size, life, life, grav, col, true});
}

void VfxSystem::spawnBurst(Rng& rng, Vec2 pos, int count, float minSpd, float maxSpd, Color col, float grav) {
    for (int i = 0; i < count; ++i) {
        float a = rng.range(0.0f, kTwoPi);
        float s = rng.range(minSpd, maxSpd);
        spawnParticle(pos, {std::cos(a) * s, std::sin(a) * s}, rng.range(2.2f, 5.2f), rng.range(0.24f, 0.58f), col, grav);
    }
}

void VfxSystem::spawnRing(Vec2 pos, float maxR, float life, Color col) {
    shockwaves.push_back({pos, 8.0f, maxR, life, life, col});
}

void VfxSystem::spawnDebrisBurst(Rng& rng, Vec2 pos, int count, Vec2 biasDir,
                                 Color bodyCol, Color trimCol, float speedScale) {
    for (int i = 0; i < count; ++i) {
        if (debris.size() >= 64) debris.erase(debris.begin());
        float a = rng.range(-kPi * 0.92f, -kPi * 0.08f);
        float spd = rng.range(120.0f, 300.0f) * speedScale;
        DebrisChunk d;
        d.pos = pos + Vec2{rng.range(-8.0f, 8.0f), rng.range(-8.0f, 8.0f)};
        d.vel = Vec2{std::cos(a) * spd, std::sin(a) * spd} + biasDir * (rng.range(70.0f, 165.0f) * speedScale);
        d.rot = rng.range(0.0f, kTwoPi);
        d.rotVel = rng.range(-14.0f, 14.0f);
        d.w = rng.range(5.5f, 11.5f);
        d.h = rng.range(4.0f, 8.0f);
        d.life = d.maxLife = rng.range(1.6f, 2.5f);
        d.color = bodyCol;
        d.trimColor = trimCol;
        debris.push_back(d);
    }
}

void VfxSystem::spawnVfxBurst(YimuVfxId id, Vec2 pos, float height, float life, float rot,
                              Color col, bool flipX, bool additive, int palette) {
    if (vfxBursts.size() >= 48) vfxBursts.erase(vfxBursts.begin());
    const auto& vr = getYimuVfxRect(id);
    WorldVfxBurst vb;
    vb.id = id;
    vb.pos = pos;
    vb.h = height;
    vb.w = height * vr.aspect;
    vb.rot = rot;
    vb.life = vb.maxLife = life;
    vb.flipX = flipX;
    vb.additive = additive;
    vb.palette = palette;
    vb.color = col;
    vfxBursts.push_back(vb);
}

void VfxSystem::spawnAfterimage(const Afterimage& img) {
    afterimages.push_back(img);
}

void VfxSystem::spawnDamageNum(Rng& rng, Vec2 worldPos, int dmg, bool crit, const char* suffix) {
    if (floatingNums.size() > 36) floatingNums.erase(floatingNums.begin());
    FloatingNumber fn;
    fn.pos = worldPos;
    fn.vel = {rng.range(-22.f, 22.f), crit ? -92.0f : -66.0f};
    fn.text = std::to_string(dmg) + (suffix ? std::string(suffix) : "");
    fn.life = fn.maxLife = crit ? 0.82f : 0.58f;
    fn.scale = crit ? 2.1f : 1.55f;
    fn.color = crit ? Color{1.0f, 0.90f, 0.40f, 1.0f} : Color{0.62f, 1.0f, 0.95f, 1.0f};
    floatingNums.push_back(fn);
}

void VfxSystem::spawnInternalNum(Rng& rng, Vec2 worldPos, int amount) {
    if (amount <= 0) return;
    if (floatingNums.size() > 36) floatingNums.erase(floatingNums.begin());
    FloatingNumber fn;
    fn.pos = worldPos;
    fn.vel = {rng.range(-16.f, 16.f), -58.0f};
    fn.text = "IN+" + std::to_string(amount);
    fn.life = fn.maxLife = 0.66f;
    fn.scale = 1.35f;
    fn.color = {0.82f, 0.56f, 1.0f, 1.0f};
    floatingNums.push_back(fn);
}

void VfxSystem::addShake(float duration, float intensity) {
    shakeTimer = std::max(shakeTimer, duration);
    shakeIntensity = std::max(shakeIntensity, intensity);
}

Vec2 VfxSystem::sampleShakeOffset(Rng& rng) const {
    if (shakeTimer <= 0.0f) return {0.0f, 0.0f};
    float mag = shakeIntensity * clampf(shakeTimer * 4.5f, 0.0f, 1.0f);
    return {rng.range(-mag, mag), rng.range(-mag, mag)};
}

} // namespace gd
