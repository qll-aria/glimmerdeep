cmake_minimum_required(VERSION 3.22.1)
project("glimmerdeep" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(glimmerdeep SHARED
    # =========================================================================
    # FROZEN ENGINE CORE (Physics, Platform, Audio, Renderer, Level Loader)
    # =========================================================================
    engine/physics/physics_world.cpp
    audio.cpp
    renderer.cpp
    level.cpp
    jni_bridge.cpp

    # =========================================================================
    # CONTENT REGISTRIES, PERSISTENCE & VFX SYSTEM
    # =========================================================================
    game/data/content_registry.cpp
    game/data/player_data.cpp
    game/vfx/vfx_system.cpp
    game/world/save_manager.cpp

    # =========================================================================
    # MODULAR GAMEPLAY: HERO, COMBAT, 18 SKILLS, ENEMIES & POLYMORPHIC BOSSES
    # =========================================================================
    game_core.cpp
    game_save.cpp
    game_player.cpp
    game/combat/combat_pipeline.cpp
    game/combat/skills_silk.cpp
    game/combat/skills_aegis.cpp
    game/combat/skills_astral.cpp
    game/enemies/enemy_system.cpp
    boss.cpp
    bosses_extra.cpp

    # =========================================================================
    # MODULAR RENDERING & UI OVERLAYS
    # =========================================================================
    game/render/world_renderer.cpp
    game/render/hero_vfx_renderer.cpp
    game/render/astral_vfx_renderer.cpp
    game/render/hud_renderer.cpp
    game/render/debug_overlay.cpp
    ui_menus.cpp
    ui_shrine.cpp
    ui_map.cpp
)

# ENGINE_CONTRACT.md seal gate: enforce zero-warning builds for every full compile (assembleDebug included).
target_compile_options(glimmerdeep PRIVATE -Wall -Wextra -Wunused -Werror)

find_library(log-lib log)
find_library(android-lib android)
find_library(gles3-lib GLESv3)
find_library(egl-lib EGL)
find_library(aaudio-lib aaudio)

target_link_libraries(glimmerdeep
    ${log-lib}
    ${android-lib}
    ${gles3-lib}
    ${egl-lib}
    ${aaudio-lib}
    m
)
