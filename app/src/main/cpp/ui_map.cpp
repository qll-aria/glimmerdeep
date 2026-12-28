#include "game.h"
#include "ui_chrome.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gd {

void Game::moveMapCursor(int dx, int dy) {
    const RoomMeta* cur = world_.findMeta(ui_.mapSelectedRoomId);
    if (!cur) {
        ui_.mapSelectedRoomId = pd_.isRoomMapped(pd_.curRoomId) ? pd_.curRoomId : "r1";
        return;
    }
    float cx = static_cast<float>(cur->mapX) + cur->mapW * 0.5f;
    float cy = static_cast<float>(cur->mapY) + cur->mapH * 0.5f;

    std::string bestId;
    float bestScore = 1e9f;
    for (const auto& rm : world_.rooms()) {
        if (rm.id == "r_cliff" || rm.id == cur->id) continue;
        if (!pd_.isRoomMapped(rm.id)) continue;
        float rx = static_cast<float>(rm.mapX) + rm.mapW * 0.5f;
        float ry = static_cast<float>(rm.mapY) + rm.mapH * 0.5f;
        float vx = rx - cx, vy = ry - cy;
        float proj = vx * static_cast<float>(dx) + vy * static_cast<float>(dy);
        if (proj <= 0.15f) continue;
        float perp = std::fabs(vx * static_cast<float>(dy) - vy * static_cast<float>(dx));
        float score = proj + perp * 2.15f;
        if (score < bestScore) {
            bestScore = score;
            bestId = rm.id;
        }
    }
    if (!bestId.empty()) {
        ui_.mapSelectedRoomId = bestId;
        audio_.playSfx(SfxId::MenuMove);
    }
}

void Game::cycleDetailMapRoom(int delta) {
    std::vector<std::string> mappedList;
    for (const auto& rm : world_.rooms()) {
        if (rm.id == "r_cliff") continue;
        if (pd_.isRoomMapped(rm.id)) mappedList.push_back(rm.id);
    }
    if (mappedList.empty()) return;
    int idx = 0;
    for (int i = 0; i < static_cast<int>(mappedList.size()); ++i) {
        if (mappedList[i] == ui_.mapSelectedRoomId) { idx = i; break; }
    }
    int next = (idx + delta + static_cast<int>(mappedList.size())) % static_cast<int>(mappedList.size());
    if (mappedList[next] != ui_.mapSelectedRoomId) {
        ui_.mapSelectedRoomId = mappedList[next];
        audio_.playSfx(SfxId::MenuMove);
    }
}

void Game::renderLocalMinimap(float x, float y, float w, float h) {
    BiomePalette pal = getBiomePalette(room_.meta.biome);
    ui::drawOrnatePanel(renderer_, x, y, w, h, 0.92f, 15.f, {0.92f, 0.94f, 0.98f, 0.92f}, false);

    float hdrH = 18.0f;
    float hdrCY = y + 4.f + hdrH * 0.5f;
    renderer_.drawRectGradV(x + 5.f, y + 4.f, w - 10.f, hdrH,
                            {0.032f, 0.056f, 0.098f, 0.82f}, {0.018f, 0.032f, 0.062f, 0.55f}, false);
    ui::drawHorizontalRule(renderer_, x + 7.f, y + 4.f + hdrH, w - 14.f, 1.0f, ui::kGoldDim.withAlpha(0.55f), 0.18f);

    std::string shortTitle = room_.meta.displayName;
    auto dotPos = shortTitle.find(" · ");
    if (dotPos != std::string::npos) shortTitle = shortTitle.substr(0, dotPos);
    renderer_.drawTextUtf8CenteredY(shortTitle, x + 9.f, hdrCY, 10.0f, ui::kIvory.withAlpha(0.95f), TextAlign::Left, true);
    renderer_.drawAsciiCenteredY("MAP", x + w - 9.f, hdrCY, 0.88f, ui::kGoldDim.withAlpha(0.85f), TextAlign::Right);

    float gx = x + 7.0f, gy = y + hdrH + 7.0f;
    float gw = w - 14.0f, gh = h - hdrH - 13.0f;
    if (room_.cols <= 0 || room_.rows <= 0) return;

    float fitScale = std::min(gw / static_cast<float>(room_.cols), gh / static_cast<float>(room_.rows));
    float tilePx = std::max(fitScale, 2.75f);
    float mapWpx = room_.cols * tilePx;
    float mapHpx = room_.rows * tilePx;

    float pTileX = hero_.pos.x / kTileSize;
    float pTileY = hero_.pos.y / kTileSize;

    float offX = gx + (gw - mapWpx) * 0.5f;
    float offY = gy + (gh - mapHpx) * 0.5f;
    if (mapWpx > gw) {
        float idealX = gx + gw * 0.5f - pTileX * tilePx;
        offX = clampf(idealX, gx + gw - mapWpx, gx);
    }
    if (mapHpx > gh) {
        float idealY = gy + gh * 0.5f - pTileY * tilePx;
        offY = clampf(idealY, gy + gh - mapHpx, gy);
    }

    int cMin = std::max(0, static_cast<int>(std::floor((gx - offX) / tilePx)));
    int cMax = std::min(room_.cols - 1, static_cast<int>(std::ceil((gx + gw - offX) / tilePx)));
    int rMin = std::max(0, static_cast<int>(std::floor((gy - offY) / tilePx)));
    int rMax = std::min(room_.rows - 1, static_cast<int>(std::ceil((gy + gh - offY) / tilePx)));

    float vx0 = std::max(gx, offX), vy0 = std::max(gy, offY);
    float vx1 = std::min(gx + gw, offX + mapWpx), vy1 = std::min(gy + gh, offY + mapHpx);
    if (vx1 > vx0 && vy1 > vy0) {
        renderer_.drawRect(vx0, vy0, vx1 - vx0, vy1 - vy0, {0.015f, 0.032f, 0.068f, 0.90f}, false);
    }

    Color solidCol = lerpColor(pal.tileFill, pal.tileEdge, 0.55f).withAlpha(0.95f);
    Color topGlow  = pal.accentA.withAlpha(0.82f);
    Color platCol  = pal.accentA.withAlpha(0.72f);

    for (int r = rMin; r <= rMax; ++r) {
        float ry = offY + r * tilePx;
        float ry0 = std::max(gy, ry);
        float ry1 = std::min(gy + gh, ry + tilePx + 0.3f);
        if (ry1 <= ry0) continue;
        for (int c = cMin; c <= cMax; ++c) {
            TileType t = room_.tileAt(c, r);
            if (t == TileType::Empty) continue;
            float rx = offX + c * tilePx;
            float rx0 = std::max(gx, rx);
            float rx1 = std::min(gx + gw, rx + tilePx + 0.3f);
            if (rx1 <= rx0) continue;
            float cw = rx1 - rx0, ch = ry1 - ry0;
            switch (t) {
                case TileType::Solid:
                case TileType::SlopeUpRight:
                case TileType::SlopeUpLeft:
                case TileType::BreakableWall:
                case TileType::BreakableFloor:
                    renderer_.drawRect(rx0, ry0, cw, ch, solidCol, false);
                    if (r > 0 && !room_.isSolid(c, r - 1)) {
                        renderer_.drawRect(rx0, ry0, cw, std::min(ch, std::max(1.0f, tilePx * 0.32f)), topGlow, false);
                    }
                    break;
                case TileType::OneWay:
                    renderer_.drawRect(rx0, ry0, cw, std::min(ch, std::max(1.2f, tilePx * 0.42f)), platCol, false);
                    break;
                case TileType::SpikeUp:
                case TileType::SpikeDown:
                    renderer_.drawRect(rx0, ry0 + ch * 0.15f, cw, ch * 0.70f, {0.98f, 0.28f, 0.54f, 0.95f}, false);
                    break;
                case TileType::SpiritVent:
                    renderer_.drawRect(rx0, ry0, cw, ch, {0.14f, 0.48f, 0.58f, 0.62f}, false);
                    break;
                case TileType::SpiritNode:
                    renderer_.drawCircle((rx0 + rx1) * 0.5f, (ry0 + ry1) * 0.5f, std::max(2.2f, tilePx * 0.65f), {0.42f, 1.0f, 0.98f, 0.98f}, false);
                    break;
                case TileType::SaveShrine:
                    renderer_.drawCircle((rx0 + rx1) * 0.5f, (ry0 + ry1) * 0.5f, std::max(2.6f, tilePx * 0.78f), {0.32f, 1.0f, 0.80f, 0.98f}, false);
                    break;
                default: break;
            }
        }
    }

    float cvx0 = clampf(offX + (camPos_.x / kTileSize) * tilePx, gx, gx + gw);
    float cvy0 = clampf(offY + (camPos_.y / kTileSize) * tilePx, gy, gy + gh);
    float cvx1 = clampf(offX + ((camPos_.x + kVirtualW) / kTileSize) * tilePx, gx, gx + gw);
    float cvy1 = clampf(offY + ((camPos_.y + kVirtualH) / kTileSize) * tilePx, gy, gy + gh);
    if (cvx1 - cvx0 > 4.f && cvy1 - cvy0 > 4.f) {
        Color vc{0.85f, 0.98f, 1.0f, 0.28f};
        renderer_.drawRect(cvx0, cvy0, cvx1 - cvx0, 1.0f, vc, false);
        renderer_.drawRect(cvx0, cvy1 - 1.f, cvx1 - cvx0, 1.0f, vc, false);
        renderer_.drawRect(cvx0, cvy0, 1.0f, cvy1 - cvy0, vc, false);
        renderer_.drawRect(cvx1 - 1.f, cvy0, 1.0f, cvy1 - cvy0, vc, false);
    }

    float pulse = 0.65f + 0.35f * std::sin(time_.globalTime() * 7.0f);
    float px = clampf(offX + pTileX * tilePx, gx + 7.f, gx + gw - 7.f);
    float py = clampf(offY + pTileY * tilePx, gy + 8.f, gy + gh - 8.f);
    if (renderer_.hasYimuVfx()) {
        float ih = 15.0f + pulse * 1.4f;
        float iw = ih * getYimuVfxRect(YimuVfxId::CompassHead).aspect;
        renderer_.drawCircle(px, py, 7.2f, pal.accentA.withAlpha(0.32f * pulse), false);
        renderer_.drawUiVfxIcon(YimuVfxId::CompassHead, px, py, iw, ih, {1.f, 1.f, 1.f, 0.98f});
    } else {
        renderer_.drawCircle(px, py, 4.2f, pal.accentA.withAlpha(0.45f * pulse), false);
        renderer_.drawCircle(px, py, 2.5f, {1.0f, 1.0f, 1.0f, 1.0f}, false);
    }
}

void Game::renderWorldMapOverlay() {
    float a = ui_.anim.overlayAlpha;
    ui::drawAtmosphericBackdrop(renderer_, a, 0.85f, {0.22f, 0.26f, 0.34f, 0.15f});
    renderer_.flushUiLayer();

    float z = ui_.anim.mapZoom;
    float mw = 804.0f * z, mh = 468.0f * z;
    float x = (kVirtualW - mw) * 0.5f;
    float y = (kVirtualH - mh) * 0.5f;

    // Level 2: Zoomed Detailed Region Map of the selected charted room
    if (ui_.mapDetailMode || ui_.mapDetailAnim > 0.08f) {
        const RoomMeta* selRm = world_.findMeta(ui_.mapSelectedRoomId);
        if (!selRm) selRm = &room_.meta;
        float dz = lerpf(0.92f, 1.0f, ui_.mapDetailAnim);
        float dw = mw * dz, dh = mh * dz;
        float dx = (kVirtualW - dw) * 0.5f, dy = (kVirtualH - dh) * 0.5f;
        renderRoomDetailMap(*selRm, dx, dy, dw, dh, a * clampf(ui_.mapDetailAnim * 1.4f, 0.0f, 1.0f), true);
        return;
    }

    // Level 1: Hand-Crafted Antique Cartographer World Map (Silksong Cartography!)
    ui::drawOrnatePanel(renderer_, x, y, mw, mh, a, 28.f, {1.0f, 0.96f, 0.90f, 0.98f}, false);
    if (renderer_.hasUiChrome()) {
        float px = x + 16.f * z, py = y + 52.f * z, pw = mw - 32.f * z, ph = mh - 134.f * z;
        renderer_.drawUiChrome(UiChromeId::MapParchmentBg, px + pw * 0.5f, py + ph * 0.5f, pw, ph,
                               {0.94f, 0.90f, 0.82f, 0.90f * a}, false);
        renderer_.drawUiChrome(UiChromeId::CompassRose, x + mw - 66.f * z, y + mh - 124.f * z,
                               80.f * z, 80.f * z, {0.96f, 0.88f, 0.64f, 0.44f * a}, false);
    }
    ui::drawCornerFiligrees(renderer_, x + 6.f, y + 6.f, mw - 12.f, mh - 12.f, 48.f * z, a, {0.96f, 0.88f, 0.66f, 0.70f});

    int totalRooms = world_.storyRoomCount();
    int mappedCnt = 0;
    for (const auto& rm : world_.rooms()) {
        if (rm.id != "r_cliff" && pd_.isRoomMapped(rm.id)) mappedCnt++;
    }
    int pct = std::min(100, static_cast<int>(100.0f * static_cast<float>(mappedCnt) / static_cast<float>(std::max(1, totalRooms))));
    std::string mapHeader = "萤渊舆图  ·  已绘 " + std::to_string(pct) + "% (" +
                            std::to_string(mappedCnt) + "/" + std::to_string(totalRooms) + ")";
    if (mappedCnt >= totalRooms) {
        mapHeader += "  ·  ★ 全清";
    } else if (!pd_.pendingMapRooms.empty()) {
        mapHeader += "  ·  +" + std::to_string(pd_.pendingMapRooms.size()) + " 待回灵泉绘入";
    }
    renderer_.drawTextUtf8(mapHeader, x + mw * 0.5f, y + 10.0f, 15.0f, ui::kIvory.withAlpha(a), TextAlign::Center, true);
    ui::drawTitleDivider(renderer_, x + mw * 0.5f, y + 41.f * z, 236.f * z, a, {0.96f, 0.88f, 0.64f, 0.84f});

    float padX = 42.0f, padTop = 58.0f, padBot = 94.0f;
    float cellW = (mw - padX * 2.0f) / 16.5f;
    float cellH = (mh - padTop - padBot) / 6.3f;

    if (!pd_.isRoomMapped(ui_.mapSelectedRoomId)) {
        ui_.mapSelectedRoomId = pd_.isRoomMapped(pd_.curRoomId) ? pd_.curRoomId : "r1";
    }

    // Subtle antique-ink connection routes between adjacent charted regions
    for (const auto& rm : world_.rooms()) {
        if (rm.id == "r_cliff" || !pd_.isRoomMapped(rm.id)) continue;
        float cx1 = x + padX + (rm.mapX + rm.mapW * 0.5f) * cellW;
        float cy1 = y + padTop + (rm.mapY + rm.mapH * 0.5f) * cellH;
        for (const auto& ex : rm.exits) {
            if (!pd_.isRoomMapped(ex.targetRoom) || rm.id >= ex.targetRoom) continue;
            const RoomMeta* tr = world_.findMeta(ex.targetRoom);
            if (!tr) continue;
            float cx2 = x + padX + (tr->mapX + tr->mapW * 0.5f) * cellW;
            float cy2 = y + padTop + (tr->mapY + tr->mapH * 0.5f) * cellH;
            renderer_.drawLine({cx1, cy1}, {cx2, cy2}, 1.5f, {0.82f, 0.74f, 0.52f, 0.34f * a}, false);
        }
    }

    float pulse = 0.55f + 0.45f * std::sin(time_.globalTime() * 5.6f);
    const RoomMeta* selectedMeta = nullptr;

    for (const auto& rm : world_.rooms()) {
        if (rm.id == "r_cliff") continue;
        if (!pd_.isRoomMapped(rm.id)) continue; // Silksong Cartography Fog-of-War

        bool isCur = (rm.id == pd_.curRoomId);
        bool isSel = (rm.id == ui_.mapSelectedRoomId);
        if (isSel) selectedMeta = &rm;

        float rx = x + padX + rm.mapX * cellW;
        float ry = y + padTop + rm.mapY * cellH;
        float rw = rm.mapW * cellW - 4.5f;
        float rh = rm.mapH * cellH - 4.5f;
        BiomePalette bp = getBiomePalette(rm.biome);

        renderer_.drawRect(rx + 2.f, ry + 3.f, rw, rh, {0.008f, 0.012f, 0.025f, 0.52f * a}, false);
        Color baseInk = lerpColor({0.045f, 0.062f, 0.098f, 1.0f}, bp.accentA, isSel ? 0.52f : (isCur ? 0.36f : 0.24f));
        Color topInk  = lerpColor(baseInk, {0.96f, 0.92f, 0.80f, 1.0f}, isSel ? 0.14f : 0.05f);
        renderer_.drawRectGradV(rx, ry, rw, rh, topInk.withAlpha(0.92f * a), baseInk.withAlpha(0.94f * a), false);

        Color rimCol = isSel ? ui::kGold.withAlpha(a) : lerpColor(ui::kGoldDim, bp.accentA, 0.45f).withAlpha(0.76f * a);
        float bw = isSel ? 2.0f : 1.2f;
        renderer_.drawRect(rx, ry, rw, bw, rimCol, false);
        renderer_.drawRect(rx, ry + rh - bw, rw, bw, rimCol.withAlpha(rimCol.a * 0.72f), false);
        renderer_.drawRect(rx, ry, bw, rh, rimCol.withAlpha(rimCol.a * 0.84f), false);
        renderer_.drawRect(rx + rw - bw, ry, bw, rh, rimCol.withAlpha(rimCol.a * 0.84f), false);

        if (isSel) {
            float pad = 4.0f + pulse * 1.6f;
            float cl = 8.0f;
            Color rc = ui::kGold.withAlpha(a);
            renderer_.drawLine({rx - pad, ry - pad}, {rx - pad + cl, ry - pad}, 2.0f, rc, false);
            renderer_.drawLine({rx - pad, ry - pad}, {rx - pad, ry - pad + cl}, 2.0f, rc, false);
            renderer_.drawLine({rx + rw + pad, ry - pad}, {rx + rw + pad - cl, ry - pad}, 2.0f, rc, false);
            renderer_.drawLine({rx + rw + pad, ry - pad}, {rx + rw + pad, ry - pad + cl}, 2.0f, rc, false);
            renderer_.drawLine({rx - pad, ry + rh + pad}, {rx - pad + cl, ry + rh + pad}, 2.0f, rc, false);
            renderer_.drawLine({rx - pad, ry + rh + pad}, {rx - pad, ry + rh + pad - cl}, 2.0f, rc, false);
            renderer_.drawLine({rx + rw + pad, ry + rh + pad}, {rx + rw + pad - cl, ry + rh + pad}, 2.0f, rc, false);
            renderer_.drawLine({rx + rw + pad, ry + rh + pad}, {rx + rw + pad, ry + rh + pad - cl}, 2.0f, rc, false);
        }

        // Pulsing mystery doorway notch leading to an UNCHARTED region
        Color hintCol = ui::kGold.withAlpha(0.92f * pulse * a);
        for (const auto& ex : rm.exits) {
            if (!pd_.isRoomMapped(ex.targetRoom)) {
                if (ex.id == 0)      renderer_.drawRect(rx - 3.f, ry + rh * 0.5f - 4.f, 4.f, 8.f, hintCol, false);
                else if (ex.id == 1) renderer_.drawRect(rx + rw - 1.f, ry + rh * 0.5f - 4.f, 4.f, 8.f, hintCol, false);
                else if (ex.id == 2) renderer_.drawRect(rx + rw * 0.5f - 4.f, ry - 3.f, 8.f, 4.f, hintCol, false);
                else if (ex.id == 3) renderer_.drawRect(rx + rw * 0.5f - 4.f, ry + rh - 1.f, 8.f, 4.f, hintCol, false);
            }
        }

        bool hasAnyItems = (!rm.itemUids.empty() || !rm.altarAbilities.empty());
        if (hasAnyItems) {
            bool allCleared = true;
            for (const auto& uid : rm.itemUids) {
                if (!pd_.collectedIds.count(uid)) { allCleared = false; break; }
            }
            for (AbilityType ab : rm.altarAbilities) {
                if (ab == AbilityType::AirDash && !pd_.hasAirDash) allCleared = false;
                if (ab == AbilityType::DoubleJump && !pd_.hasDoubleJump) allCleared = false;
                if (ab == AbilityType::LumenSlam && !pd_.hasLumenSlam) allCleared = false;
            }
            if (allCleared) {
                renderer_.drawAscii("*", rx + rw - 9.f, ry + 4.f, 1.25f, ui::kGold.withAlpha(a), TextAlign::Center);
            }
        }

        if (isCur) {
            if (renderer_.hasYimuVfx()) {
                float ih = 24.0f + pulse * 2.2f;
                float iw = ih * getYimuVfxRect(YimuVfxId::CompassHead).aspect;
                renderer_.drawSoftGlow(rx + rw * 0.5f, ry + rh * 0.5f, 18.0f, {1.0f, 0.78f, 0.42f, (0.34f + 0.18f * pulse) * a});
                renderer_.drawUiVfxIcon(YimuVfxId::CompassHead, rx + rw * 0.5f, ry + rh * 0.5f, iw, ih, {1.f, 1.f, 1.f, a});
            } else {
                renderer_.drawCircle(rx + rw * 0.5f, ry + rh * 0.5f, 5.8f, ui::kIvory.withAlpha((0.72f + 0.28f * pulse) * a), false);
            }
        }
        renderer_.drawTextUtf8(rm.id, rx + 5.f, ry + 4.f, 10.0f, ui::kIvory.withAlpha(0.95f * a), TextAlign::Left, true);
    }

    // Selected Region Details Footer Bar
    float footY = y + mh - 76.0f;
    float footW = mw - 36.f;
    renderer_.drawRectGradV(x + 18.f, footY, footW, 60.0f,
                            {0.028f, 0.046f, 0.082f, 0.90f * a},
                            {0.014f, 0.024f, 0.046f, 0.94f * a}, false);
    renderer_.drawRectGradH(x + 18.f, footY, footW * 0.5f, 1.3f,
                            ui::kGoldDim.withAlpha(0.08f * a), ui::kGold.withAlpha(0.75f * a), false);
    renderer_.drawRectGradH(x + 18.f + footW * 0.5f, footY, footW * 0.5f, 1.3f,
                            ui::kGold.withAlpha(0.75f * a), ui::kGoldDim.withAlpha(0.08f * a), false);

    if (selectedMeta) {
        int remItems = 0;
        for (const auto& uid : selectedMeta->itemUids) if (!pd_.collectedIds.count(uid)) remItems++;
        for (AbilityType ab : selectedMeta->altarAbilities) {
            if (ab == AbilityType::AirDash && !pd_.hasAirDash) remItems++;
            if (ab == AbilityType::DoubleJump && !pd_.hasDoubleJump) remItems++;
            if (ab == AbilityType::LumenSlam && !pd_.hasLumenSlam) remItems++;
        }
        bool isHere = (selectedMeta->id == pd_.curRoomId);
        std::string selTitle = "选中区域：" + selectedMeta->displayName + (isHere ? "  【当前所在】" : "");
        std::string selStat = (selectedMeta->itemUids.empty() && selectedMeta->altarAbilities.empty())
            ? "殿堂 / 枢纽区域"
            : (remItems == 0 ? "★ 本区宝物已全清" : ("剩余未拾宝物：" + std::to_string(remItems)));
        renderer_.drawTextUtf8(selTitle, x + 32.f, footY + 9.f, 14.4f, ui::kGold.withAlpha(a), TextAlign::Left, true);
        renderer_.drawTextUtf8(selStat, x + mw - 32.f, footY + 11.f, 12.6f,
                               remItems == 0 ? Color{0.56f, 0.96f, 0.80f, a} : ui::kIvory.withAlpha(0.92f * a), TextAlign::Right, true);
    }
    renderer_.drawTextUtf8("方向键 / 摇杆 切换区域  ·  [A] 展开区域详图  ·  Select / [B] 返回游戏",
                           x + mw * 0.5f, footY + 37.f, 11.8f, ui::kIvoryDim.withAlpha(0.92f * a), TextAlign::Center, false);
}

void Game::renderRoomDetailMap(const RoomMeta& rm, float x, float y, float w, float h, float alpha, bool interactivePanel) {
    BiomePalette pal = getBiomePalette(rm.biome);
    ui::drawOrnatePanel(renderer_, x, y, w, h, alpha, 28.f, {1.0f, 0.96f, 0.90f, 0.98f}, false);
    if (renderer_.hasUiChrome()) {
        float px = x + 16.f, py = y + 52.f, pw = w - 32.f, ph = h - (interactivePanel ? 116.f : 68.f);
        renderer_.drawUiChrome(UiChromeId::MapParchmentBg, px + pw * 0.5f, py + ph * 0.5f, pw, ph,
                               {0.88f, 0.86f, 0.80f, 0.78f * alpha}, false);
        renderer_.drawUiChrome(UiChromeId::CompassRose, x + w - 58.f, y + h - (interactivePanel ? 94.f : 48.f),
                               64.f, 64.f, {0.94f, 0.86f, 0.62f, 0.34f * alpha}, false);
    }
    ui::drawCornerFiligrees(renderer_, x + 6.f, y + 6.f, w - 12.f, h - 12.f, 44.f, alpha, {0.96f, 0.88f, 0.66f, 0.70f});

    bool isHere = (rm.id == pd_.curRoomId);
    std::string header = "区域详图  ·  " + rm.displayName + (isHere ? "  【当前位置】" : "");
    renderer_.drawTextUtf8(header, x + w * 0.5f, y + 10.0f, 15.0f, ui::kIvory.withAlpha(alpha), TextAlign::Center, true);
    ui::drawTitleDivider(renderer_, x + w * 0.5f, y + 39.f, 206.f, alpha, {0.96f, 0.88f, 0.64f, 0.84f});

    float gx = x + 68.0f, gy = y + 72.0f;
    float gw = w - 136.0f, gh = h - 150.0f;
    if (rm.cols <= 0 || rm.rows <= 0) return;

    float tilePx = std::min(gw / static_cast<float>(rm.cols), gh / static_cast<float>(rm.rows));
    float mapWpx = rm.cols * tilePx;
    float mapHpx = rm.rows * tilePx;
    float offX = gx + (gw - mapWpx) * 0.5f;
    float offY = gy + (gh - mapHpx) * 0.5f;

    renderer_.drawRect(offX - 4.f, offY - 4.f, mapWpx + 8.f, mapHpx + 8.f, {0.010f, 0.020f, 0.042f, 0.92f * alpha}, false);
    Color fRim = ui::kGoldDim.withAlpha(0.68f * alpha);
    renderer_.drawRect(offX - 4.f, offY - 4.f, mapWpx + 8.f, 1.2f, fRim, false);
    renderer_.drawRect(offX - 4.f, offY + mapHpx + 2.8f, mapWpx + 8.f, 1.2f, fRim, false);
    renderer_.drawRect(offX - 4.f, offY - 4.f, 1.2f, mapHpx + 8.f, fRim, false);
    renderer_.drawRect(offX + mapWpx + 2.8f, offY - 4.f, 1.2f, mapHpx + 8.f, fRim, false);

    std::string tileKeyBuf;
    tileKeyBuf.reserve(32);
    const bool hasBroken = !pd_.brokenTiles.empty();
    auto liveTileAt = [&](int c, int r) -> TileType {
        TileType t = rm.baseTileAt(c, r);
        if (hasBroken && (t == TileType::BreakableWall || t == TileType::BreakableFloor || t == TileType::SpiritNode)) {
            char tmp[48];
            int n = std::snprintf(tmp, sizeof(tmp), "%s:%d:%d", rm.id.c_str(), c, r);
            tileKeyBuf.assign(tmp, static_cast<size_t>(std::max(0, n)));
            if (pd_.brokenTiles.count(tileKeyBuf)) return TileType::Empty;
        }
        return t;
    };
    auto isSolidTile = [&](int c, int r) -> bool {
        TileType t = liveTileAt(c, r);
        return t == TileType::Solid || t == TileType::BreakableWall ||
               t == TileType::BreakableFloor || t == TileType::SpiritVent;
    };

    Color solidCol = lerpColor(pal.tileFill, pal.tileEdge, 0.62f).withAlpha(0.96f * alpha);
    Color topGlow  = pal.accentA.withAlpha(0.88f * alpha);
    Color platCol  = pal.accentA.withAlpha(0.78f * alpha);

    for (int r = 0; r < rm.rows; ++r) {
        float ry = offY + r * tilePx;
        for (int c = 0; c < rm.cols; ++c) {
            TileType t = liveTileAt(c, r);
            if (t == TileType::Empty) continue;
            float rx = offX + c * tilePx;
            switch (t) {
                case TileType::Solid:
                case TileType::SlopeUpRight:
                case TileType::SlopeUpLeft:
                case TileType::BreakableWall:
                case TileType::BreakableFloor:
                    renderer_.drawRect(rx, ry, tilePx + 0.35f, tilePx + 0.35f, solidCol, false);
                    if (r > 0 && !isSolidTile(c, r - 1)) {
                        renderer_.drawRect(rx, ry, tilePx + 0.35f, std::max(1.4f, tilePx * 0.28f), topGlow, false);
                    }
                    break;
                case TileType::OneWay:
                    renderer_.drawRect(rx, ry, tilePx + 0.25f, std::max(1.8f, tilePx * 0.36f), platCol, false);
                    break;
                case TileType::SpikeUp:
                case TileType::SpikeDown:
                    renderer_.drawRect(rx, ry + tilePx * 0.18f, tilePx, tilePx * 0.68f, {0.98f, 0.28f, 0.56f, 0.96f * alpha}, false);
                    break;
                case TileType::SpiritVent:
                    renderer_.drawRect(rx, ry, tilePx, tilePx, {0.16f, 0.54f, 0.66f, 0.72f * alpha}, false);
                    break;
                case TileType::SpiritNode:
                    renderer_.drawCircle(rx + tilePx * 0.5f, ry + tilePx * 0.5f, std::max(3.2f, tilePx * 0.65f), {0.42f, 1.0f, 0.98f, alpha}, false);
                    break;
                case TileType::BounceMushroom:
                    renderer_.drawCircle(rx + tilePx * 0.5f, ry + tilePx * 0.5f, std::max(2.4f, tilePx * 0.50f), {0.82f, 0.44f, 1.0f, 0.92f * alpha}, false);
                    break;
                case TileType::PogoBud:
                    renderer_.drawCircle(rx + tilePx * 0.5f, ry + tilePx * 0.5f, std::max(2.0f, tilePx * 0.42f), {0.45f, 1.0f, 0.96f, 0.85f * alpha}, false);
                    break;
                case TileType::SaveShrine: {
                    float sx = rx + tilePx * 0.5f, sy = ry + tilePx * 0.5f;
                    renderer_.drawSoftGlow(sx, sy, std::max(10.f, tilePx * 1.8f), {0.30f, 1.0f, 0.82f, 0.55f * alpha});
                    renderer_.drawRotatedRect(sx, sy, std::max(6.f, tilePx * 0.95f), std::max(6.f, tilePx * 0.95f), kPi * 0.25f, {0.36f, 1.0f, 0.84f, alpha}, false);
                    break;
                }
                default: break;
            }
        }
    }

    float pulse = 0.65f + 0.35f * std::sin(time_.globalTime() * 7.0f);
    int remItems = 0, totItems = 0;
    for (const auto& mi : rm.mapItems) {
        (void)mi;
        totItems++;
        if (!pd_.collectedIds.count(mi.uid)) remItems++;
    }
    for (const auto& ma : rm.mapAltars) {
        totItems++;
        bool got = (ma.ability == AbilityType::AirDash && pd_.hasAirDash) ||
                   (ma.ability == AbilityType::DoubleJump && pd_.hasDoubleJump) ||
                   (ma.ability == AbilityType::LumenSlam && pd_.hasLumenSlam);
        if (!got) remItems++;
    }
    if (totItems > 0) {
        std::string sumTxt = "本房秘宝 " + std::to_string(totItems - remItems) + "/" + std::to_string(totItems);
        renderer_.drawTextUtf8(sumTxt, x + w - 24.f, y + 15.f, 11.8f,
                               (remItems == 0 ? Color{0.56f, 0.96f, 0.80f, 0.95f * alpha} : ui::kGold.withAlpha(0.95f * alpha)),
                               TextAlign::Right, true);
    }

    for (const auto& ex : rm.exits) {
        bool targetMapped = pd_.isRoomMapped(ex.targetRoom);
        std::string tLabel = targetMapped ? ex.targetRoom : "???";
        Color ec = targetMapped ? Color{0.68f, 0.96f, 0.96f, 0.95f * alpha} : Color{1.0f, 0.88f, 0.44f, 0.95f * pulse * alpha};
        int sumIdx = 0, cnt = 0;
        if (ex.id == 0 || ex.id == 1) {
            int ecCol = (ex.id == 0) ? 0 : (rm.cols - 1);
            int rLo = std::max(0, static_cast<int>(ex.minCoord / kTileSize));
            int rHi = std::min(rm.rows - 1, static_cast<int>(ex.maxCoord / kTileSize));
            for (int r = rLo; r <= rHi; ++r) {
                if (!isSolidTile(ecCol, r)) { sumIdx += r; cnt++; }
            }
            float ey = offY + ((cnt > 0 ? (static_cast<float>(sumIdx) / cnt) : (rm.rows * 0.5f)) + 0.5f) * tilePx;
            float exPos = (ex.id == 0) ? (offX - 10.f) : (offX + mapWpx + 10.f);
            renderer_.drawTextUtf8((ex.id == 0 ? (tLabel + " ←") : ("→ " + tLabel)),
                                   exPos, ey - 7.f, 11.2f, ec, ex.id == 0 ? TextAlign::Right : TextAlign::Left, true);
        } else {
            int erRow = (ex.id == 2) ? 0 : (rm.rows - 1);
            int cLo = std::max(0, static_cast<int>(ex.minCoord / kTileSize));
            int cHi = std::min(rm.cols - 1, static_cast<int>(ex.maxCoord / kTileSize));
            for (int c = cLo; c <= cHi; ++c) {
                if (!isSolidTile(c, erRow)) { sumIdx += c; cnt++; }
            }
            float exPos = offX + ((cnt > 0 ? (static_cast<float>(sumIdx) / cnt) : (rm.cols * 0.5f)) + 0.5f) * tilePx;
            float ey = (ex.id == 2) ? (offY - 19.f) : (offY + mapHpx + 5.f);
            renderer_.drawTextUtf8((ex.id == 2 ? ("↑ " + tLabel) : ("↓ " + tLabel)),
                                   exPos, ey, 11.2f, ec, TextAlign::Center, true);
        }
    }

    if (isHere) {
        float px = offX + (hero_.pos.x / kTileSize) * tilePx;
        float py = offY + (hero_.pos.y / kTileSize) * tilePx;
        renderer_.drawSoftGlow(px, py, 20.0f, {1.0f, 0.72f, 0.38f, 0.65f * pulse * alpha});
        renderer_.drawRing(px, py, 12.5f + pulse * 2.2f, 0.18f, {1.0f, 0.90f, 0.48f, 0.88f * alpha}, false);
        if (renderer_.hasYimuVfx()) {
            float ih = 25.0f + pulse * 2.4f;
            float iw = ih * getYimuVfxRect(YimuVfxId::CompassHead).aspect;
            renderer_.drawUiVfxIcon(YimuVfxId::CompassHead, px, py - 1.0f, iw, ih, {1.f, 1.f, 1.f, alpha});
        } else {
            renderer_.drawCircle(px, py, 4.2f, {1.0f, 1.0f, 1.0f, alpha}, false);
        }
    }

    if (interactivePanel) {
        float ly = y + h - 58.0f;
        float lw = w - 36.f;
        renderer_.drawRectGradV(x + 18.f, ly, lw, 44.0f,
                                {0.028f, 0.046f, 0.082f, 0.90f * alpha},
                                {0.014f, 0.024f, 0.046f, 0.94f * alpha}, false);
        renderer_.drawRectGradH(x + 18.f, ly, lw * 0.5f, 1.2f,
                                ui::kGoldDim.withAlpha(0.08f * alpha), ui::kGold.withAlpha(0.70f * alpha), false);
        renderer_.drawRectGradH(x + 18.f + lw * 0.5f, ly, lw * 0.5f, 1.2f,
                                ui::kGold.withAlpha(0.70f * alpha), ui::kGoldDim.withAlpha(0.08f * alpha), false);
        renderer_.drawTextUtf8("图例：岩壁/平台 · 红=尖刺 · 绿菱=灵泉 · 金环=当前位置（暗墙秘宝不标点位）",
                               x + w * 0.5f, ly + 6.f, 10.8f, ui::kIvoryDim.withAlpha(0.90f * alpha), TextAlign::Center, false);
        renderer_.drawTextUtf8("[B] 返回 " + std::to_string(world_.storyRoomCount()) + " 区世界舆图  ·  ←/→ 或 L1/R1 切换其他已绘区域  ·  Select 退出地图",
                               x + w * 0.5f, ly + 23.f, 11.6f, ui::kGold.withAlpha(0.96f * alpha), TextAlign::Center, true);
    }
}

} // namespace gd
