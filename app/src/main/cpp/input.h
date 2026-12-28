#pragma once

#include <cmath>
#include <cstdint>
#include <mutex>

namespace gd {

namespace KeyCode {
    constexpr int DPAD_UP = 19;
    constexpr int DPAD_DOWN = 20;
    constexpr int DPAD_LEFT = 21;
    constexpr int DPAD_RIGHT = 22;
    constexpr int DPAD_CENTER = 23;
    constexpr int BACK = 4;
    constexpr int ENTER = 66;
    constexpr int SPACE = 62;
    constexpr int SHIFT_LEFT = 59;
    constexpr int ESCAPE = 111;

    constexpr int KEY_W = 51;
    constexpr int KEY_A = 29;
    constexpr int KEY_S = 47;
    constexpr int KEY_D = 32;
    constexpr int KEY_Q = 45;
    constexpr int KEY_E = 33;
    constexpr int KEY_J = 38;
    constexpr int KEY_K = 39;
    constexpr int KEY_L = 40;
    constexpr int KEY_I = 37;
    constexpr int KEY_U = 49;
    constexpr int KEY_M = 41;

    constexpr int BUTTON_A = 96;
    constexpr int BUTTON_B = 97;
    constexpr int BUTTON_X = 99;
    constexpr int BUTTON_Y = 100;
    constexpr int BUTTON_L1 = 102;
    constexpr int BUTTON_R1 = 103;
    constexpr int BUTTON_L2 = 104;
    constexpr int BUTTON_R2 = 105;
    constexpr int BUTTON_START = 108;
    constexpr int BUTTON_SELECT = 109;
}

// v0.0 Clean 1-Button-1-Action Layout:
//   Jump      = A (Xbox) / B (Nintendo)
//   Slash     = X (Xbox) / Y (Nintendo)
//   Heal      = B (Xbox) / A (Nintendo)
//   Dash      = R2 (analog or digital)
//   Butterfly = L2 (analog or digital — Nine Sols Mystic Nymph!)
//   Skill1    = Y (Xbox) / X (Nintendo) — Custom Active Skill Slot 1
//   Skill2    = L1                      — Custom Active Skill Slot 2
//   Skill3    = R1                      — Custom Active Skill Slot 3
enum class Action : int {
    Left = 0,
    Right,
    Up,
    Down,
    DpadUp,
    Jump,
    Slash,
    Heal,
    Dash,
    Butterfly,
    Skill1,
    Skill2,
    Skill3,
    Pause,
    Map,
    TabLeft,
    TabRight,
    Confirm,
    Cancel,
    Count
};

class InputManager {
public:
    void onKeyEvent(int keyCode, bool down) {
        std::lock_guard<std::mutex> lk(mtx_);
        auto setBtn = [down](bool& heldRef, bool& latchRef) {
            heldRef = down;
            if (down) latchRef = true;
        };
        switch (keyCode) {
            case KeyCode::DPAD_LEFT:  case KeyCode::KEY_A: setBtn(rawKeyLeft_, latLeft_); break;
            case KeyCode::DPAD_RIGHT: case KeyCode::KEY_D: setBtn(rawKeyRight_, latRight_); break;
            case KeyCode::DPAD_UP:    case KeyCode::KEY_W: setBtn(rawKeyUp_, latUp_); break;
            case KeyCode::DPAD_DOWN:  case KeyCode::KEY_S: setBtn(rawKeyDown_, latDown_); break;

            case KeyCode::BUTTON_A: setBtn(rawA_, latA_); break;
            case KeyCode::BUTTON_B: setBtn(rawB_, latB_); break;
            case KeyCode::BUTTON_X: setBtn(rawX_, latX_); break;
            case KeyCode::BUTTON_Y: setBtn(rawY_, latY_); break;
            case KeyCode::BUTTON_L1: setBtn(rawL1_, latL1_); break;
            case KeyCode::BUTTON_R1: setBtn(rawR1_, latR1_); break;
            case KeyCode::BUTTON_L2:
                rawL2_ = down;
                if (down && lt_ <= 0.35f) latL2_ = true;
                break;
            case KeyCode::BUTTON_R2:
                rawR2_ = down;
                if (down && rt_ <= 0.35f) latR2_ = true;
                break;
            case KeyCode::BUTTON_START: case KeyCode::ESCAPE: setBtn(rawStart_, latStart_); break;
            case KeyCode::BUTTON_SELECT: case KeyCode::KEY_M: setBtn(rawSelect_, latSelect_); break;
            case KeyCode::BACK: setBtn(rawBack_, latBack_); break;

            // Keyboard fallbacks
            case KeyCode::SPACE: case KeyCode::KEY_K: setBtn(kbJump_, latKbJump_); break;
            case KeyCode::KEY_J: setBtn(kbSlash_, latKbSlash_); break;
            case KeyCode::KEY_L: case KeyCode::SHIFT_LEFT: setBtn(kbDash_, latKbDash_); break;
            case KeyCode::KEY_U: setBtn(kbHeal_, latKbHeal_); break;
            case KeyCode::KEY_I: setBtn(kbSkill1_, latKbSkill1_); break;
            case KeyCode::KEY_Q: setBtn(kbButterfly_, latKbButterfly_); break;
            case KeyCode::KEY_E: setBtn(kbSkill3_, latKbSkill3_); break;
            case KeyCode::ENTER: case KeyCode::DPAD_CENTER: setBtn(kbConfirm_, latKbConfirm_); break;
            default: break;
        }
    }

    void onAxisEvent(float lx, float ly, float rx, float ry, float hatX, float hatY, float lt, float rt) {
        std::lock_guard<std::mutex> lk(mtx_);
        lx_ = lx;
        ly_ = ly;
        rx_ = rx;
        ry_ = ry;
        if (hatY < -0.5f && hatY_ >= -0.5f) latHatUp_ = true;
        hatX_ = hatX;
        hatY_ = hatY;
        if (lt > 0.35f && lt_ <= 0.35f && !rawL2_) latLt_ = true;
        if (rt > 0.35f && rt_ <= 0.35f && !rawR2_) latRt_ = true;
        lt_ = lt;
        rt_ = rt;
    }

    void onTouchTap(float /*nx*/, float /*ny*/, bool down) {
        std::lock_guard<std::mutex> lk(mtx_);
        if (down) touchJustTapped_ = true;
    }

    void resetAll() {
        std::lock_guard<std::mutex> lk(mtx_);
        rawKeyLeft_ = rawKeyRight_ = rawKeyUp_ = rawKeyDown_ = false;
        rawA_ = rawB_ = rawX_ = rawY_ = rawL1_ = rawR1_ = rawL2_ = rawR2_ = rawStart_ = rawSelect_ = rawBack_ = false;
        kbJump_ = kbSlash_ = kbDash_ = kbHeal_ = kbSkill1_ = kbSkill3_ = kbButterfly_ = kbConfirm_ = false;
        latLeft_ = latRight_ = latUp_ = latDown_ = false;
        latA_ = latB_ = latX_ = latY_ = latL1_ = latR1_ = latL2_ = latR2_ = latStart_ = latSelect_ = latBack_ = false;
        latKbJump_ = latKbSlash_ = latKbDash_ = latKbHeal_ = latKbSkill1_ = latKbSkill3_ = latKbButterfly_ = latKbConfirm_ = false;
        latLt_ = latRt_ = latHatUp_ = false;
        lx_ = ly_ = rx_ = ry_ = hatX_ = hatY_ = lt_ = rt_ = 0.0f;
        touchJustTapped_ = false;
    }

    void beginStep(bool nintendoLayout) {
        std::lock_guard<std::mutex> lk(mtx_);
        bool next[static_cast<int>(Action::Count)] = {};
        bool latched[static_cast<int>(Action::Count)] = {};

        float mx = lx_;
        float my = ly_;
        if (std::fabs(hatX_) > 0.35f) mx = hatX_;
        if (std::fabs(hatY_) > 0.35f) my = hatY_;
        if (rawKeyLeft_) mx = -1.0f;
        if (rawKeyRight_) mx = 1.0f;
        if (rawKeyUp_) my = -1.0f;
        if (rawKeyDown_) my = 1.0f;
        moveX_ = mx;
        moveY_ = my;
        analogX_ = lx_;
        analogY_ = ly_;
        rightX_ = rx_;
        rightY_ = ry_;
        dpadHeld_ = rawKeyLeft_ || rawKeyRight_ || rawKeyUp_ || rawKeyDown_
                 || (std::fabs(hatX_) > 0.35f) || (std::fabs(hatY_) > 0.35f);

        // Clean physical position mapping for Xbox vs Nintendo face print:
        //   Bottom = Jump, Left = Slash, Right = Heal, Top = Skill1 (Y on Xbox / X on Nintendo)
        bool jumpBtn   = nintendoLayout ? rawB_ : rawA_;
        bool jumpLat   = nintendoLayout ? latB_ : latA_;
        bool healBtn   = nintendoLayout ? rawA_ : rawB_;
        bool healLat   = nintendoLayout ? latA_ : latB_;
        bool slashBtn  = nintendoLayout ? rawY_ : rawX_;
        bool slashLat  = nintendoLayout ? latY_ : latX_;
        bool skill1Btn = nintendoLayout ? rawX_ : rawY_;
        bool skill1Lat = nintendoLayout ? latX_ : latY_;

        next[(int)Action::Left]      = (mx < -0.35f);
        next[(int)Action::Right]     = (mx >  0.35f);
        next[(int)Action::Up]        = (my < -0.45f);
        next[(int)Action::Down]      = (my >  0.45f);
        // Physical D-Pad Up ONLY (never triggered by Left Analog Stick!)
        next[(int)Action::DpadUp]    = rawKeyUp_ || (hatY_ < -0.5f);
        next[(int)Action::Jump]      = jumpBtn || kbJump_;
        next[(int)Action::Slash]     = slashBtn || kbSlash_;
        next[(int)Action::Heal]      = healBtn || kbHeal_;
        next[(int)Action::Dash]      = rawR2_ || (rt_ > 0.35f) || kbDash_;
        next[(int)Action::Butterfly] = rawL2_ || (lt_ > 0.35f) || kbButterfly_;
        next[(int)Action::Skill1]    = skill1Btn || kbSkill1_;
        next[(int)Action::Skill2]    = rawL1_;
        next[(int)Action::Skill3]    = rawR1_ || kbSkill3_;
        next[(int)Action::Pause]     = rawStart_ || rawBack_;
        next[(int)Action::Map]       = rawSelect_;
        next[(int)Action::TabLeft]   = rawL1_;
        next[(int)Action::TabRight]  = rawR1_;
        next[(int)Action::Confirm]   = rawA_ || kbConfirm_ || touchJustTapped_;
        next[(int)Action::Cancel]    = rawB_ || rawBack_;
        bool physConfirmNext         = rawA_ || kbConfirm_;
        bool physConfirmLat          = latA_ || latKbConfirm_;

        latched[(int)Action::Left]      = latLeft_;
        latched[(int)Action::Right]     = latRight_;
        latched[(int)Action::Up]        = latUp_;
        latched[(int)Action::Down]      = latDown_;
        latched[(int)Action::DpadUp]    = latUp_ || latHatUp_;
        latched[(int)Action::Jump]      = jumpLat || latKbJump_;
        latched[(int)Action::Slash]     = slashLat || latKbSlash_;
        latched[(int)Action::Heal]      = healLat || latKbHeal_;
        latched[(int)Action::Dash]      = latR2_ || latRt_ || latKbDash_;
        latched[(int)Action::Butterfly] = latL2_ || latLt_ || latKbButterfly_;
        latched[(int)Action::Skill1]    = skill1Lat || latKbSkill1_;
        latched[(int)Action::Skill2]    = latL1_;
        latched[(int)Action::Skill3]    = latR1_ || latKbSkill3_;
        latched[(int)Action::Pause]     = latStart_ || latBack_;
        latched[(int)Action::Map]       = latSelect_;
        latched[(int)Action::TabLeft]   = latL1_;
        latched[(int)Action::TabRight]  = latR1_;
        latched[(int)Action::Confirm]   = latA_ || latKbConfirm_ || touchJustTapped_;
        latched[(int)Action::Cancel]    = latB_ || latBack_;

        latLeft_ = latRight_ = latUp_ = latDown_ = false;
        latA_ = latB_ = latX_ = latY_ = latL1_ = latR1_ = latL2_ = latR2_ = latStart_ = latSelect_ = latBack_ = false;
        latKbJump_ = latKbSlash_ = latKbDash_ = latKbHeal_ = latKbSkill1_ = latKbSkill3_ = latKbButterfly_ = latKbConfirm_ = false;
        latLt_ = latRt_ = latHatUp_ = false;
        touchJustTapped_ = false;

        for (int i = 0; i < (int)Action::Count; ++i) {
            bool effective = next[i] || latched[i];
            pressed_[i]  = (effective && !held_[i]);
            released_[i] = !next[i] && held_[i];
            held_[i]     = next[i];
        }
        physConfirmPressed_ = ((physConfirmNext || physConfirmLat) && !physConfirmHeld_);
        physConfirmHeld_    = physConfirmNext;
    }

    bool held(Action a) const { return held_[(int)a]; }
    bool pressed(Action a) const { return pressed_[(int)a]; }
    bool released(Action a) const { return released_[(int)a]; }
    bool physicalConfirmPressed() const { return physConfirmPressed_; }
    float moveX() const { return moveX_; }
    float moveY() const { return moveY_; }
    float analogX() const { return analogX_; }
    float analogY() const { return analogY_; }
    float rightX() const { return rightX_; }
    float rightY() const { return rightY_; }
    bool dpadHeld() const { return dpadHeld_; }

private:
    std::mutex mtx_;
    bool rawKeyLeft_ = false, rawKeyRight_ = false, rawKeyUp_ = false, rawKeyDown_ = false;
    bool rawA_ = false, rawB_ = false, rawX_ = false, rawY_ = false;
    bool rawL1_ = false, rawR1_ = false, rawL2_ = false, rawR2_ = false, rawStart_ = false, rawSelect_ = false, rawBack_ = false;
    bool kbJump_ = false, kbSlash_ = false, kbDash_ = false, kbHeal_ = false, kbSkill1_ = false, kbSkill3_ = false, kbButterfly_ = false, kbConfirm_ = false;

    bool latLeft_ = false, latRight_ = false, latUp_ = false, latDown_ = false;
    bool latA_ = false, latB_ = false, latX_ = false, latY_ = false;
    bool latL1_ = false, latR1_ = false, latL2_ = false, latR2_ = false, latStart_ = false, latSelect_ = false, latBack_ = false;
    bool latKbJump_ = false, latKbSlash_ = false, latKbDash_ = false, latKbHeal_ = false, latKbSkill1_ = false, latKbSkill3_ = false, latKbButterfly_ = false, latKbConfirm_ = false;
    bool latLt_ = false, latRt_ = false, latHatUp_ = false;

    float lx_ = 0.0f, ly_ = 0.0f, rx_ = 0.0f, ry_ = 0.0f, hatX_ = 0.0f, hatY_ = 0.0f, lt_ = 0.0f, rt_ = 0.0f;
    bool touchJustTapped_ = false;

    float moveX_ = 0.0f, moveY_ = 0.0f;
    float analogX_ = 0.0f, analogY_ = 0.0f;
    float rightX_ = 0.0f, rightY_ = 0.0f;
    bool dpadHeld_ = false;
    bool physConfirmHeld_ = false;
    bool physConfirmPressed_ = false;
    bool held_[(int)Action::Count] = {};
    bool pressed_[(int)Action::Count] = {};
    bool released_[(int)Action::Count] = {};
};

} // namespace gd
