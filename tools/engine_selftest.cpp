// Comprehensive ARM64 C++17 Engine & Silksong Architecture Self-Test for Glimmerdeep
// Verifies:
//   1. GlimmerPhysics (AABB, anti-tunneling, OneWay, SpiritVent mask, 45-deg slopes,
//      MovingSolids, 5px ceiling corner correction, DDA raycast, ForceVolumes, RP6 jump parity)
//   2. TimeController (120Hz fixed-step & hitstop freeze-frame semantics)
//   3. EventBus (domain event dispatch & listener isolation)
//   4. PlayerData (22-pt economy, Veins, Crests/Skills/Jades, WorldFlagStore, Silksong Map Cartography)
//   5. HeroState HSM (formal HeroStateId transition invariants & cleanup)
//   6. SaveManager (V6 + MAPPED_ROOM + WORLD_FLAG + WORLD_INT + CFG_DBG round-trip & legacy migration)
//   7. Content Registries (Crests, 18 Skills, 16 Jades, 7 EnemySpecs, 3 BossSpecs single-source invariants)

#include "../app/src/main/cpp/engine/physics/physics_world.h"
#include "../app/src/main/cpp/boss.h"
#include "../app/src/main/cpp/engine/core/combat_types.h"
#include "../app/src/main/cpp/engine/core/event_bus.h"
#include "../app/src/main/cpp/engine/core/time_controller.h"
#include "../app/src/main/cpp/game/data/content_registry.h"
#include "../app/src/main/cpp/game/data/player_data.h"
#include "../app/src/main/cpp/game/hero/hero_state.h"
#include "../app/src/main/cpp/game/world/save_manager.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <vector>

using namespace gd;

namespace {

std::vector<TileType> makeRoom(int cols, int rows) {
    std::vector<TileType> t(static_cast<size_t>(cols * rows), TileType::Empty);
    for (int c = 0; c < cols; ++c) {
        t[static_cast<size_t>(0 * cols + c)] = TileType::Solid;
        t[static_cast<size_t>((rows - 1) * cols + c)] = TileType::Solid;
    }
    for (int r = 0; r < rows; ++r) {
        t[static_cast<size_t>(r * cols + 0)] = TileType::Solid;
        t[static_cast<size_t>(r * cols + (cols - 1))] = TileType::Solid;
    }
    return t;
}

void setT(std::vector<TileType>& t, int cols, int c, int r, TileType v) {
    t[static_cast<size_t>(r * cols + c)] = v;
}

void testPhysics() {
    constexpr float kDt = TimeController::kFixedDt;
    const int cols = 30, rows = 18;
    auto tiles = makeRoom(cols, rows);
    for (int c = 5; c <= 10; ++c) setT(tiles, cols, c, 12, TileType::OneWay);
    for (int r = 10; r <= 16; ++r) setT(tiles, cols, 14, r, TileType::SpiritVent);
    setT(tiles, cols, 18, 16, TileType::SlopeUpRight);
    setT(tiles, cols, 19, 16, TileType::Solid);
    setT(tiles, cols, 20, 16, TileType::Solid);
    setT(tiles, cols, 21, 16, TileType::SlopeUpLeft);
    setT(tiles, cols, 8, 8, TileType::Solid);

    PhysicsWorld world;
    world.bindTileGrid(cols, rows, kTileSize, &tiles);

    // 1. SpiritVent bitmask isolation
    Rect ventBox{14 * kTileSize + 4.0f, 13 * kTileSize + 4.0f, 20.0f, 20.0f};
    assert(!world.canOccupy(ventBox, CollisionLayer::kPlayerSolid));
    assert(world.canOccupy(ventBox, CollisionLayer::kButterflySolid));

    // 2. Anti-tunneling at 2800 px/s
    setT(tiles, cols, 12, 15, TileType::Solid);
    setT(tiles, cols, 12, 16, TileType::Solid);
    {
        KinematicBody b;
        b.pos = {10.5f * kTileSize, 16.0f * kTileSize};
        b.vel = {2800.0f, 0.0f};
        b.halfW = 10.0f; b.halfH = 14.0f;
        ContactState cs;
        bool everHitRight = false;
        for (int i = 0; i < 6; ++i) {
            world.moveAndCollide(b, kDt, cs);
            if (cs.hitRight) everHitRight = true;
        }
        assert(everHitRight && cs.wallDir == 1);
        assert(b.pos.x <= 12.0f * kTileSize - b.halfW + 0.05f);
    }
    setT(tiles, cols, 12, 15, TileType::Empty);
    setT(tiles, cols, 12, 16, TileType::Empty);

    // 3. OneWay platform land + drop-through test
    {
        KinematicBody b;
        b.pos = {7.5f * kTileSize, 12.0f * kTileSize - 20.0f};
        b.vel = {0.0f, 180.0f};
        ContactState cs;
        for (int i = 0; i < 30; ++i) world.moveAndCollide(b, kDt, cs);
        assert(cs.onGround && cs.onOneWay);
        b.dropThroughOneWay = true;
        b.vel = {0.0f, 120.0f};
        for (int i = 0; i < 20; ++i) world.moveAndCollide(b, kDt, cs);
        assert(!cs.onOneWay && b.pos.y > 12.0f * kTileSize);
    }

    // 4. 45-degree slope ascent onto plateau
    {
        KinematicBody b;
        b.pos = {17.5f * kTileSize, 17.0f * kTileSize - 14.01f};
        b.vel = {180.0f, 0.0f};
        ContactState cs;
        for (int i = 0; i < 45; ++i) {
            b.vel.y = std::min(680.0f, b.vel.y + 1650.0f * kDt);
            world.moveAndCollide(b, kDt, cs);
        }
        assert(b.pos.x > 18.8f * kTileSize && b.pos.y < 16.0f * kTileSize);
    }

    // 5. MovingSolid horizontal & vertical carry + Gate flag opening
    {
        MovingSolid plat;
        plat.kind = MovingSolidKind::Platform;
        plat.startPos = {3.0f * kTileSize, 14.0f * kTileSize};
        plat.endPos = {6.0f * kTileSize, 12.0f * kTileSize};
        plat.rect = {plat.startPos.x, plat.startPos.y, 96.0f, 16.0f};
        plat.speed = 120.0f;
        plat.pauseTime = 0.0f;
        int pid = world.addMovingSolid(plat);

        KinematicBody rider;
        rider.pos = {plat.startPos.x + 48.0f, plat.startPos.y - 14.01f};
        ContactState rcs;
        world.moveAndCollide(rider, kDt, rcs);
        assert(rcs.onGround && rcs.ridingSolidId == pid);

        float startX = rider.pos.x, startY = rider.pos.y;
        for (int i = 0; i < 40; ++i) {
            world.stepDynamicSolids(kDt, [](const std::string&) { return false; });
            rider.vel.y = std::min(680.0f, rider.vel.y + 1650.0f * kDt);
            world.moveAndCollide(rider, kDt, rcs);
        }
        assert(rider.pos.x > startX + 10.0f && rider.pos.y < startY - 5.0f && rcs.onGround && rcs.ridingSolidId == pid);
        world.clearDynamic();

        MovingSolid gate;
        gate.kind = MovingSolidKind::Gate;
        gate.startPos = {24.0f * kTileSize, 14.0f * kTileSize};
        gate.endPos = {24.0f * kTileSize, 10.0f * kTileSize};
        gate.rect = {gate.startPos.x, gate.startPos.y, 32.0f, 96.0f};
        gate.speed = 320.0f;
        gate.unlockFlag = "lever_gate_test";
        world.addMovingSolid(gate);

        assert(!world.canOccupy({24.0f * kTileSize + 4.f, 15.0f * kTileSize, 20.f, 28.f}, CollisionLayer::kPlayerSolid));
        for (int i = 0; i < 90; ++i) {
            world.stepDynamicSolids(kDt, [](const std::string& f) { return f == "lever_gate_test"; });
        }
        assert(world.canOccupy({24.0f * kTileSize + 4.f, 15.0f * kTileSize, 20.f, 28.f}, CollisionLayer::kPlayerSolid));
        world.clearDynamic();
    }

    // 6. Ceiling corner correction
    {
        KinematicBody b;
        b.pos = {259.0f - 10.0f, 288.0f + 14.0f + 2.0f};
        b.vel = {0.0f, -400.0f};
        b.enableCornerCorrection = true;
        b.cornerCorrectionPx = 5.0f;
        ContactState cs;
        world.moveAndCollide(b, kDt, cs);
        assert(!cs.hitCeiling && b.vel.y < -350.0f);
    }

    // 7. Continuous DDA Raycast + Swept AABB + ForceVolume + RP6 jump parity
    RaycastHit rh = world.raycast({5.0f * kTileSize, 13.5f * kTileSize}, {1.0f, 0.0f}, 400.0f, CollisionLayer::kHarpoonSolid);
    assert(rh.hit && rh.tileX == 14);
    RaycastHit rhBf = world.raycast({5.0f * kTileSize, 13.5f * kTileSize}, {1.0f, 0.0f}, 400.0f, CollisionLayer::kButterflySolid);
    assert(!rhBf.hit || rhBf.tileX != 14);

    SweepHit sh = world.sweepBox({10.0f * kTileSize, 13.0f * kTileSize, 20.0f, 28.0f}, {200.0f, 0.0f}, CollisionLayer::kPlayerSolid);
    assert(sh.hit && sh.fraction < 1.0f && sh.normal.x < -0.5f);

    {
        ForceVolume up;
        up.kind = ForceVolumeKind::Updraft;
        up.bounds = {64.0f, 64.0f, 96.0f, 192.0f};
        up.force = {0.0f, -2100.0f};
        up.gravityMult = 0.55f;
        world.addForceVolume(up);
        ContactState cs;
        world.sampleForceVolumes({96.0f, 128.0f, 20.0f, 28.0f}, cs);
        assert(cs.inUpdraft && cs.envAccel.y < -2000.0f && cs.envGravityMult < 0.6f);
        world.clearDynamic();
    }
    auto measureJump = [&](float jv) {
        PhysicsConfig cfg;
        KinematicBody b;
        b.pos = {4.0f * kTileSize, 17.0f * kTileSize - 14.01f};
        b.vel = {0.0f, -jv};
        float startY = b.pos.y, minY = startY;
        ContactState cs;
        for (int i = 0; i < 120; ++i) {
            float g = cfg.gravity * ((std::fabs(b.vel.y) < cfg.apexThreshold) ? cfg.apexGravityMult : 1.0f);
            b.vel.y = std::min(cfg.maxFallSpeed, b.vel.y + g * kDt);
            world.moveAndCollide(b, kDt, cs);
            minY = std::min(minY, b.pos.y);
            if (b.vel.y > 0.0f) break;
        }
        return startY - minY;
    };
    float hDef = measureJump(635.0f), hRp6 = measureJump(700.0f);
    assert(hDef > 118.0f && hDef < 130.0f);
    assert(hRp6 > 144.0f && hRp6 < 156.0f);

    // 8. BattleArena light-gate external blockers (left/right 10px strips)
    {
        const int cCols = 24, cRows = 14;
        auto ct = makeRoom(cCols, cRows);
        PhysicsWorld cw;
        cw.bindTileGrid(cCols, cRows, kTileSize, &ct);
        const float T = kTileSize;
        // Arena bounds {5*T, 4*T, 14*T, 9*T}: left gate [5*T, 5*T+10], right gate [19*T-10, 19*T]
        std::vector<Rect> gates = {
            {5.0f * T, 4.0f * T, 10.0f, 9.0f * T},
            {19.0f * T - 10.0f, 4.0f * T, 10.0f, 9.0f * T}
        };
        cw.setExternalBlockers(gates);
        assert(!cw.canOccupy({5.0f * T + 2.0f, 8.0f * T, 6.0f, 20.0f}, CollisionLayer::kPlayerSolid));

        // Leftward push from inside must stop against the inner face of left gate (5*T + 10)
        KinematicBody b;
        b.pos = {8.0f * T, 13.0f * T - 14.01f};
        b.vel = {-600.0f, 0.0f};
        b.halfW = 10.0f; b.halfH = 14.0f;
        ContactState cs;
        bool hitLeftGate = false, hitRightGate = false;
        for (int i = 0; i < 60; ++i) {
            b.vel.x = -600.0f;
            b.vel.y = std::min(680.0f, b.vel.y + 1650.0f * kDt);
            cw.moveAndCollide(b, kDt, cs);
            if (cs.hitLeft) hitLeftGate = true;
        }
        assert(hitLeftGate && b.pos.x - b.halfW >= 5.0f * T + 10.0f - 0.05f);
        assert(b.pos.x < 6.0f * T);

        // Raycast and sweepBox must also stop at the gate (no harpoon/ray escape)
        RaycastHit gr = cw.raycast({8.0f * T, 10.0f * T}, {-1.0f, 0.0f}, 300.0f, CollisionLayer::kHarpoonSolid);
        assert(gr.hit && std::fabs(gr.point.x - (5.0f * T + 10.0f)) < 0.5f);
        SweepHit gs = cw.sweepBox({b.pos.x - 10.0f, b.pos.y - 14.0f, 20.0f, 28.0f}, {-200.0f, 0.0f}, CollisionLayer::kPlayerSolid);
        assert(gs.hit && gs.endPos.x - 10.0f >= 5.0f * T + 10.0f - 0.05f);

        // Rightward push must stop against inner face of right gate (19*T - 10)
        for (int i = 0; i < 120; ++i) {
            b.vel.x = 600.0f;
            b.vel.y = std::min(680.0f, b.vel.y + 1650.0f * kDt);
            cw.moveAndCollide(b, kDt, cs);
            if (cs.hitRight) hitRightGate = true;
        }
        assert(hitRightGate && b.pos.x + b.halfW <= 19.0f * T - 10.0f + 0.05f);

        // Clearing gates restores free passage through the old gate line
        cw.clearExternalBlockers();
        for (int i = 0; i < 110; ++i) {
            b.vel.x = -600.0f;
            b.vel.y = std::min(680.0f, b.vel.y + 1650.0f * kDt);
            cw.moveAndCollide(b, kDt, cs);
        }
        assert(b.pos.x - b.halfW < 5.0f * T);
        cw.clearDynamic();
        assert(cw.canOccupy({5.0f * T + 2.0f, 8.0f * T, 6.0f, 20.0f}, CollisionLayer::kPlayerSolid));
    }

    // 9. Boss continuous bolt stepper (stepContinuousBolt) — ultra-fast boss shots cannot tunnel thin walls
    {
        auto bt = makeRoom(16, 12);
        for (int r = 1; r < 11; ++r) setT(bt, 16, 10, r, TileType::Solid); // 1-tile (32px) thin wall at col 10
        PhysicsWorld bw;
        bw.bindTileGrid(16, 12, kTileSize, &bt);

        // Single huge step from col 5 to col 13 (256px jump in one frame at 30720px/s): must stop on wall face (col 10 left)
        Vec2 p{5.0f * kTileSize, 6.0f * kTileSize};
        bool hitWall = stepContinuousBolt(bw, p, {8.0f * kTileSize, 0.0f}, CollisionLayer::kProjectileSolid);
        assert(hitWall);
        assert(p.x <= 10.0f * kTileSize + 0.01f && p.x >= 10.0f * kTileSize - 1.0f);

        // Free-space step with no obstacle advances by exact delta
        Vec2 freeP{3.0f * kTileSize, 3.0f * kTileSize};
        bool hitFree = stepContinuousBolt(bw, freeP, {24.0f, -12.0f}, CollisionLayer::kProjectileSolid);
        assert(!hitFree && std::fabs(freeP.x - (3.0f * kTileSize + 24.0f)) < 0.01f && std::fabs(freeP.y - (3.0f * kTileSize - 12.0f)) < 0.01f);
    }
}

void testCoreAndEventBus() {
    TimeController tc;
    tc.requestHitstop(0.05f);
    tc.requestHitstop(0.02f); // Never shortens a longer active hitstop!
    assert(tc.isInHitstop());
    assert(tc.consumeHitstop(0.03f));
    assert(tc.consumeHitstop(0.03f));
    assert(!tc.isInHitstop());

    EventBus bus;
    int leverCount = 0, arenaClearedCount = 0;
    std::string lastFlag;
    bus.subscribe(EventKind::LeverActivated, [&](const GameEvent& ev) {
        leverCount++;
        lastFlag = ev.tag;
    });
    bus.subscribe(EventKind::ArenaCleared, [&](const GameEvent& ev) {
        arenaClearedCount++;
        lastFlag = ev.tag;
    });
    bus.emit({EventKind::LeverActivated, {100.f, 200.f}, {}, 1, false, "r5_shortcut_lever"});
    bus.emit({EventKind::ArenaCleared, {300.f, 200.f}, {}, 0, true, "r9_gauntlet_clear"});
    assert(leverCount == 1 && arenaClearedCount == 1 && lastFlag == "r9_gauntlet_clear");
}

void testPlayerDataAndCartography() {
    PlayerData pd;
    pd.resetForNewGame();

    // Exact 22-pt economy: 4 Silk skills + 2*(2 Crest + 5 skills) = 18 unlock + 4 Spirit Refines = 22!
    assert(pd.remainingSkillUnlockCost() == 18);
    assert(pd.remainingPointCap() == 22);
    assert(pd.maxVeins() == 3);
    assert(pd.usedVeins() == getJadeCost(JadeId::QuickSlash));

    // Silksong Map Cartography lifecycle
    pd.recordRoomVisited("r1", true); // Starting Shrine room auto-charted
    assert(pd.isRoomMapped("r1") && pd.pendingMapRooms.empty());
    pd.recordRoomVisited("r2", false);
    pd.recordRoomVisited("r3", false);
    assert(pd.visitedRooms.count("r2") == 1 && !pd.isRoomMapped("r2"));
    assert(pd.pendingMapRooms.size() == 2);
    int newlyMapped = pd.flushMapAtShrine();
    assert(newlyMapped == 2);
    assert(pd.isRoomMapped("r2") && pd.isRoomMapped("r3") && pd.pendingMapRooms.empty());

    // WorldFlagStore bool + int variables + Boss flag mirroring
    pd.flags.set("r6_gate_lever", true);
    pd.flags.setInt("npc_talk_stage", 3);
    pd.bossDefeated = true;
    pd.syncWorldFlags();
    assert(pd.hasWorldFlag("boss1_defeated"));
    assert(pd.hasWorldFlag("r6_gate_lever"));
    assert(pd.flags.getInt("npc_talk_stage") == 3);
    assert(!pd.hasWorldFlag("boss2_defeated"));

    // Unowned Jade cannot be equipped; granting allows toggling within Vein cap
    assert(pd.toggleJade(JadeId::ShamanStone) == PlayerData::JadeToggleResult::Denied);
    assert(pd.grantJade(JadeId::ShamanStone));
    // ShamanStone costs 3 veins, QuickSlash uses 1 vein, maxVeins = 3 + 1(boss1) = 4 -> fits!
    assert(pd.toggleJade(JadeId::ShamanStone) == PlayerData::JadeToggleResult::Equipped);
    assert(pd.usedVeins() == 4);
}

void testHeroHsm() {
    HeroState hero;
    hero.resetForRoom();
    assert(hero.state == HeroStateId::Locomotion);

    hero.transitionTo(HeroStateId::HarpoonExtend);
    assert(hero.state == HeroStateId::HarpoonExtend && hero.harpoon.stage == HarpoonState::Extending);

    hero.transitionTo(HeroStateId::HarpoonZip);
    assert(hero.state == HeroStateId::HarpoonZip && hero.harpoon.stage == HarpoonState::Zipping);

    hero.transitionTo(HeroStateId::BashAim);
    assert(hero.state == HeroStateId::BashAim && hero.bash.aiming && hero.harpoon.stage == HarpoonState::None);

    hero.transitionTo(HeroStateId::Butterfly);
    assert(hero.state == HeroStateId::Butterfly && hero.butterfly.active && !hero.bash.aiming);

    hero.cancelOnDamage();
    assert(hero.state == HeroStateId::Locomotion && !hero.butterfly.active && !hero.slamming && !hero.sprinting);
}

void testSaveManagerRoundTrip() {
    const std::string dir = "/data/local/tmp/gd_engine_test_saves";
    mkdir(dir.c_str(), 0777);

    SaveManager sm;
    sm.setSaveDir(dir);
    WorldLoader emptyWorld;

    // 1. Round-trip modern V6+ save with MAPPED_ROOM, WORLD_FLAG, WORLD_INT
    PlayerData outPd;
    outPd.resetForNewGame();
    outPd.curRoomId = "r4";
    outPd.respawnRoomId = "r4";
    outPd.hasAirDash = true;
    outPd.skillPoints = 3;
    outPd.recordRoomVisited("r1", true);
    outPd.recordRoomVisited("r2", true);
    outPd.recordRoomVisited("r4", false); // Still pending cartography!
    outPd.flags.set("test_lever_open", true);
    outPd.flags.setInt("arena_wave_pb", 7);

    sm.writeSaveFile(0, outPd, 88.5f, false);

    PlayerData inPd;
    float inPb = 0.0f;
    bool legacyV1 = false;
    assert(sm.loadSaveFile(sm.slotFilePath(0), emptyWorld, inPd, inPb, &legacyV1));
    assert(inPd.hasAirDash && inPd.skillPoints == 3);
    assert(inPd.isRoomMapped("r1") && inPd.isRoomMapped("r2"));
    assert(!inPd.isRoomMapped("r4") && inPd.pendingMapRooms.count("r4") == 1);
    assert(inPd.hasWorldFlag("test_lever_open"));
    assert(inPd.flags.getInt("arena_wave_pb") == 7);

    // 2. Legacy save WITHOUT MAPPED_ROOM -> must auto-migrate visitedRooms into mappedRooms!
    std::string legacyPath = sm.slotFilePath(1);
    {
        std::ofstream ofs(legacyPath, std::ios::trunc);
        ofs << "ROOM r5 320 400\n"
            << "ABILITIES 1 1 0\n"
            << "STATS 6 2 3 412.5 1\n"
            << "BOSSES_V3 0 0 0\n"
            << "V5_BUILD 0 1 1 1 -1 0 8 6 7 14 13 12\n"
            << "V5_PROG 2 1 3\n"
            << "V6_EXTRA 7 0\n"
            << "WORLD_V2 1\n"
            << "VISITED r1\nVISITED r2\nVISITED r5\n";
    }
    PlayerData migPd;
    assert(sm.loadSaveFile(legacyPath, emptyWorld, migPd, inPb, &legacyV1));
    assert(!legacyV1);
    assert(migPd.isRoomMapped("r1") && migPd.isRoomMapped("r2") && migPd.isRoomMapped("r5"));
    assert(migPd.pendingMapRooms.empty());
    assert(migPd.hasWorldFlag("boss1_defeated"));

    // 3. Settings CFG_V2 backward compatibility + CFG_DBG persistence
    SaveSlotSummary dummySlots[3];
    {
        std::ofstream ofs(sm.settingsFilePath(), std::ios::trunc);
        ofs << "CFG_V2 325 635 1650 860 1.0 0.85 0.65 1 0 120 1 1\n";
    }
    PhysicsConfig loadedLegacyCfg;
    loadedLegacyCfg.showDebugOverlay = true;
    sm.loadGlobalSettings(loadedLegacyCfg, dummySlots);
    assert(loadedLegacyCfg.showFps && loadedLegacyCfg.showSpeedrunTimer && !loadedLegacyCfg.showDebugOverlay);

    loadedLegacyCfg.showDebugOverlay = true;
    sm.writeGlobalSettings(loadedLegacyCfg);
    PhysicsConfig loadedModernCfg;
    sm.loadGlobalSettings(loadedModernCfg, dummySlots);
    assert(loadedModernCfg.showDebugOverlay && loadedModernCfg.targetFps == 120);
}

void testContentRegistries() {
    // 1. Crest Registry (3 Crests)
    for (int s = 0; s < 3; ++s) {
        const auto& c = getCrestDef(static_cast<StyleId>(s));
        assert(c.shortName && c.shortName[0] != '\0');
        assert(c.title && c.title[0] != '\0');
        assert(c.subtitle && c.subtitle[0] != '\0');
        assert(c.trait && c.trait[0] != '\0');
    }
    assert(getCrestDef(StyleId::Silk).allowsAirBind);
    assert(getCrestDef(StyleId::Astral).baseMaxSoul > 130.0f && getCrestDef(StyleId::Astral).spellCostReduction >= 5.0f);

    // 2. Skill Registry (18 Skills, exact style bucketing & entities.h parity)
    for (int i = 0; i < static_cast<int>(SkillId::Count); ++i) {
        SkillId sk = static_cast<SkillId>(i);
        const auto& def = getSkillDef(sk);
        assert(def.id == sk);
        assert(def.style == static_cast<StyleId>(i / 6));
        assert(getSkillStyle(sk) == def.style);
        assert(getSkillBaseSoulCost(sk) == def.baseSoulCost);
        assert(getSkillBaseHitDamage(sk) == def.baseHitDamage);
        assert(std::fabs(getSkillBaseCooldown(sk) - def.baseCooldown) < 0.0001f);
        assert(def.name && def.name[0] != '\0');
        assert(def.line1 && def.line1[0] != '\0');
        assert(def.line2 && def.line2[0] != '\0');
    }
    assert(getSkillDef(SkillId::LumenSlam).breaksWalls && getSkillDef(SkillId::LumenSlam).breaksFloors);
    assert(!getSkillDef(SkillId::SilkHarpoon).breaksWalls);

    // 3. Jade Registry (16 Passive Jades)
    for (int i = 0; i < static_cast<int>(JadeId::Count); ++i) {
        JadeId jid = static_cast<JadeId>(i);
        const auto& jd = getJadeDef(jid);
        assert(jd.id == jid);
        assert(jd.veinCost >= 1 && jd.veinCost <= 3);
        assert(getJadeCost(jid) == jd.veinCost);
        assert(std::string(getJadeShortName(jid)) == std::string(jd.name));
        assert(jd.clue && jd.clue[0] != '\0');
    }

    // 4. Enemy Registry (7 Archetypes + Factory)
    const char expectedEnemyChars[7] = {'c', 'm', 't', 'k', 'e', 'T', 'L'};
    for (char ch : expectedEnemyChars) {
        const EnemySpec* es = findEnemySpecByChar(ch);
        assert(es != nullptr && es->mapChar == ch);
        Enemy spawned = createEnemyFromSpec(es->type, 42, {100.0f, 200.0f}, true);
        assert(spawned.id == 42 && spawned.type == es->type);
        assert(spawned.maxHp == es->maxHp && spawned.maxPoise == es->maxPoise);
        assert(spawned.shielded == es->shielded && spawned.indestructible == es->indestructible);
        assert(std::fabs(spawned.pos.y - (200.0f + es->spawnOffsetY)) < 0.01f);
    }
    assert(getEnemySpec(EnemyType::RootSentinel).maxPoise == 3);
    assert(findEnemySpecByChar('?') == nullptr);

    // 4b. Archetype parameter invariants & mapChar uniqueness (locks 1:1 parity of existing enemies)
    {
        const EnemySpec* allSpecs[7] = {
            &getEnemySpec(EnemyType::MossCrawler), &getEnemySpec(EnemyType::GlowMoth),
            &getEnemySpec(EnemyType::SporeTurret), &getEnemySpec(EnemyType::CrystalStalker),
            &getEnemySpec(EnemyType::RootSentinel), &getEnemySpec(EnemyType::TrainingDummy),
            &getEnemySpec(EnemyType::PracticeTurret)
        };
        for (int i = 0; i < 7; ++i) {
            for (int j = i + 1; j < 7; ++j) assert(allSpecs[i]->mapChar != allSpecs[j]->mapChar);
            assert(getEnemySpec(allSpecs[i]->type).type == allSpecs[i]->type);
        }
        assert(getEnemySpec(EnemyType::MossCrawler).behavior == EnemyBehavior::Patrol);
        assert(getEnemySpec(EnemyType::MossCrawler).patrolSpeed == 68.0f);
        assert(getEnemySpec(EnemyType::GlowMoth).behavior == EnemyBehavior::FlyDive);
        assert(getEnemySpec(EnemyType::SporeTurret).behavior == EnemyBehavior::Turret);
        assert(getEnemySpec(EnemyType::SporeTurret).cooldownTime == 2.15f);
        assert(getEnemySpec(EnemyType::SporeTurret).arenaSpawnAttackTimer == 1.1f);
        assert(getEnemySpec(EnemyType::PracticeTurret).behavior == EnemyBehavior::Turret);
        assert(getEnemySpec(EnemyType::PracticeTurret).cooldownTime == 2.35f);
        assert(getEnemySpec(EnemyType::CrystalStalker).behavior == EnemyBehavior::Lunge);
        assert(getEnemySpec(EnemyType::RootSentinel).behavior == EnemyBehavior::Sentinel);
        assert(getEnemySpec(EnemyType::TrainingDummy).behavior == EnemyBehavior::Dummy);
        // Built-in enemies must use classic palettes (customColors=false -> exact original pixel colors)
        for (const auto* sp : allSpecs) assert(!sp->customColors);
    }

    // 5. Boss Registry (3 Bosses + Pantheon Sequence)
    assert(bossSpecCount() == 3);
    assert(findBossSpecByChar('X') == getBossSpec(1));
    assert(findBossSpecByChar('V') == getBossSpec(2));
    assert(findBossSpecByChar('R') == getBossSpec(3));
    assert(findBossSpecById("blighthorn") == getBossSpec(1));
    assert(findBossSpecById("vespera") == getBossSpec(2));
    assert(findBossSpecById("solaria") == getBossSpec(3));
    assert(getPantheonBossForStage(1) == getBossSpec(1));
    assert(getPantheonBossForStage(2) == getBossSpec(2));
    assert(getPantheonBossForStage(3) == getBossSpec(3));
    assert(getPantheonBossForStage(4) == nullptr);
}

void testProtagonistFeelRegression() {
    constexpr float kDt = TimeController::kFixedDt;

    // 1. Locked baseline PhysicsConfig feel defaults (never drift silently)
    PhysicsConfig cfg;
    assert(std::fabs(cfg.runSpeed - 295.0f) < 1e-3f);
    assert(std::fabs(cfg.groundAccel - 2800.0f) < 1e-3f);
    assert(std::fabs(cfg.groundDecel - 3100.0f) < 1e-3f);
    assert(std::fabs(cfg.airAccel - 2000.0f) < 1e-3f);
    assert(std::fabs(cfg.airDecel - 1200.0f) < 1e-3f);
    assert(std::fabs(cfg.gravity - 1650.0f) < 1e-3f);
    assert(std::fabs(cfg.maxFallSpeed - 680.0f) < 1e-3f);
    assert(std::fabs(cfg.jumpVel - 635.0f) < 1e-3f);
    assert(std::fabs(cfg.doubleJumpVel - 715.0f) < 1e-3f);
    assert(std::fabs(cfg.jumpCutMult - 0.46f) < 1e-3f);
    assert(std::fabs(cfg.apexThreshold - 95.0f) < 1e-3f);
    assert(std::fabs(cfg.apexGravityMult - 0.58f) < 1e-3f);
    assert(std::fabs(cfg.wallSlideSpeed - 88.0f) < 1e-3f);
    assert(std::fabs(cfg.wallJumpVx - 278.0f) < 1e-3f);
    assert(std::fabs(cfg.wallJumpVy - 600.0f) < 1e-3f);
    assert(std::fabs(cfg.dashSpeed - 780.0f) < 1e-3f);
    assert(std::fabs(cfg.dashDuration - 0.165f) < 1e-4f);
    assert(std::fabs(cfg.pogoVel - 575.0f) < 1e-3f);
    assert(std::fabs(cfg.hitstopLight - 0.038f) < 1e-4f);
    assert(std::fabs(cfg.hitstopHeavy - 0.068f) < 1e-4f);

    // 2. Locked protagonist geometry & ability reach constants
    assert(std::fabs(HeroState::kWidth - 20.0f) < 1e-3f);
    assert(std::fabs(HeroState::kHeight - 28.0f) < 1e-3f);
    assert(std::fabs(HeroState::kHarpoonMaxDist - 248.0f) < 1e-3f);
    assert(std::fabs(HeroState::kButterflyMaxDist - 760.0f) < 1e-3f);
    assert(std::fabs(HeroState::kBashRange - 88.0f) < 1e-3f);
    assert(ButterflyRuntime::kTrailCap == 14);
    assert(std::fabs(ButterflyRuntime::kHalfSize - 6.5f) < 1e-3f);

    // 3. Single-wall climb invariant: wall-kick away then steer back must return to the wall
    //    with positive net height gain (~108px at baseline feel params; no drift/regression).
    {
        float x = 10.0f, y = 0.0f, vx = cfg.wallJumpVx, vy = -cfg.wallJumpVy;
        float t = 0.0f, returnedH = -1.0f;
        for (int step = 1; step < 200; ++step) {
            t += kDt;
            if (t >= 0.082f) {
                float target = -cfg.runSpeed;
                if (vx > target) vx = std::max(target, vx - cfg.airAccel * kDt);
                else vx = std::min(target, vx + cfg.airAccel * kDt);
            }
            float g = cfg.gravity * ((std::fabs(vy) < cfg.apexThreshold) ? cfg.apexGravityMult : 1.0f);
            vy = std::min(cfg.maxFallSpeed, vy + g * kDt);
            float nx = x + vx * kDt, ny = y + vy * kDt;
            if (nx - 10.0f <= 0.0f) { returnedH = -ny; break; }
            x = nx; y = ny;
        }
        assert(returnedH > 90.0f && returnedH < 130.0f);
    }

    // 4. Hero-size body (20x28) on 45-degree slope stays grounded, climbs and lands on plateau
    {
        const int cols = 20, rows = 16;
        auto tiles = makeRoom(cols, rows);
        setT(tiles, cols, 8, 14, TileType::SlopeUpRight);
        for (int c = 9; c <= 16; ++c) setT(tiles, cols, c, 14, TileType::Solid);
        PhysicsWorld world;
        world.bindTileGrid(cols, rows, kTileSize, &tiles);
        KinematicBody hero;
        hero.halfW = HeroState::kWidth * 0.5f;
        hero.halfH = HeroState::kHeight * 0.5f;
        hero.solidMask = CollisionLayer::kPlayerSolid;
        hero.enableCornerCorrection = true;
        hero.cornerCorrectionPx = 5.0f;
        hero.pos = {7.5f * kTileSize, 15.0f * kTileSize - hero.halfH - 0.05f};
        ContactState cs;
        for (int i = 0; i < 90; ++i) {
            hero.vel.x = cfg.runSpeed;
            hero.vel.y = std::min(cfg.maxFallSpeed, hero.vel.y + cfg.gravity * kDt);
            world.moveAndCollide(hero, kDt, cs);
        }
        assert(cs.onGround);
        assert(hero.pos.x > 10.0f * kTileSize);
        assert(std::fabs((hero.pos.y + hero.halfH) - 14.0f * kTileSize) < 2.5f);
    }

    // 5. Moving platform carry keeps hero grounded on the platform across diagonal travel
    {
        const int cols = 24, rows = 16;
        auto tiles = makeRoom(cols, rows);
        PhysicsWorld world;
        world.bindTileGrid(cols, rows, kTileSize, &tiles);
        MovingSolid plat;
        plat.kind = MovingSolidKind::Platform;
        plat.startPos = {6.0f * kTileSize, 12.0f * kTileSize};
        plat.endPos = {10.0f * kTileSize, 10.0f * kTileSize};
        plat.rect = {plat.startPos.x, plat.startPos.y, 96.0f, 16.0f};
        plat.speed = 140.0f;
        plat.pauseTime = 0.0f;
        int pid = world.addMovingSolid(plat);
        KinematicBody hero;
        hero.halfW = HeroState::kWidth * 0.5f;
        hero.halfH = HeroState::kHeight * 0.5f;
        hero.solidMask = CollisionLayer::kPlayerSolid;
        hero.pos = {plat.startPos.x + 48.0f, plat.startPos.y - hero.halfH - 0.05f};
        ContactState cs;
        world.moveAndCollide(hero, kDt, cs);
        assert(cs.onGround && cs.ridingSolidId == pid);
        float sx = hero.pos.x, sy = hero.pos.y;
        for (int i = 0; i < 50; ++i) {
            world.stepDynamicSolids(kDt, [](const std::string&) { return false; });
            hero.vel.y = std::min(cfg.maxFallSpeed, hero.vel.y + cfg.gravity * kDt);
            world.moveAndCollide(hero, kDt, cs);
        }
        assert(cs.onGround && cs.ridingSolidId == pid);
        assert(hero.pos.x > sx + 12.0f && hero.pos.y < sy - 8.0f);
    }
}

} // namespace

int main() {
    testPhysics();
    testCoreAndEventBus();
    testPlayerDataAndCartography();
    testHeroHsm();
    testSaveManagerRoundTrip();
    testContentRegistries();
    testProtagonistFeelRegression();
    std::printf("Glimmerdeep Sealed Foundation Engine Self-Test: ALL 7 SUITES PASSED!\n");
    return 0;
}
