// Alien Front Online (USA): port registration, widescreen projection patch, HUD rule, and
// startup hooks for dreamcomp. Game facts and disc survey: docs/findings/phase-00.md.
#include <algorithm>
#include <cstdint>
#include <cstring>

#include "dream/runtime/system.h"
#include "dreamcomp/hook.h"
#include "dreamcomp/port.h"
#include "net_hooks.hpp"

namespace {

// Flycast widescreen address for Alien Front Online (USA): 0x8CCA20B8 (RAM offset 0x00CA20B8).
// Holds the 4:3 horizontal viewport/projection scale float 320.0f (0x43A00000) during 3D
// gameplay; Flycast's 16:9 cheat writes 240.0f (0x43700000).
constexpr std::uint32_t kWidescreenAddr = 0x8CCA20B8u;
constexpr std::uint32_t kWidescreenBits4x3 = 0x43A00000u;   // 320.0f
constexpr std::uint32_t kWidescreenBits16x9 = 0x43700000u;  // 240.0f
constexpr float kBaseWidth4x3 = 320.0f;
constexpr float kAspect4x3 = 4.0f / 3.0f;
constexpr float kMaxAspect = 32.0f / 9.0f;

std::uint32_t float_bits(float v) noexcept {
    std::uint32_t u = 0;
    std::memcpy(&u, &v, sizeof(u));
    return u;
}

void apply_widescreen(dream::System& sys, float aspect) {
    // Track our own previous write so dynamic window resizes and 4:3 toggles still update when
    // the game doesn't recompute 320.0f every frame, while resetting if the game repurposes RAM.
    static bool s_wrote = false;
    static std::uint32_t s_last_written_bits = 0;

    const std::uint32_t cur_bits = sys.memory.read32(kWidescreenAddr);
    const bool is_known_scale =
        cur_bits == kWidescreenBits4x3 || cur_bits == kWidescreenBits16x9 ||
        (s_wrote && cur_bits == s_last_written_bits);
    if (!is_known_scale) {
        s_wrote = false;
        return;
    }

    const float clamped_aspect = std::clamp(aspect, kAspect4x3, kMaxAspect);
    const float target = kBaseWidth4x3 * kAspect4x3 / clamped_aspect;
    const std::uint32_t target_bits = float_bits(target);

    if (cur_bits != target_bits)
        dreamcomp::write_f32(sys.memory, kWidescreenAddr, target);

    s_wrote = true;
    s_last_written_bits = target_bits;
}

void on_port_start(dream::System& sys, dreamcomp::Settings& settings) {
    afo::net::apply_server_ip_patch(sys, settings);
}

const dreamcomp::PortInfo kInfo = [] {
    dreamcomp::PortInfo p;
    p.id = "alienfront";
    p.title = "Alien Front Online";
    p.players = 1;  // 1 local player per console (Maple Port A + VMU/Puru Puru/Microphone)
    p.show_mods = false;

    p.widescreen = &apply_widescreen;
    p.widescreen_anamorphic = true;
    p.max_aspect = kMaxAspect;

    // Clean starting HudRule for 2D overlay anchoring; refine with F1/F2 HUD editor and --dump-ta
    // once gameplay frames are captured.
    p.hud.enabled = true;
    p.hud.min_shared = 2;
    p.hud.overlay_z = 1000.0f;
    p.hud.full_width = 600.0f;
    p.hud.polygons = false;
    p.hud.backdrop_cover = 0.6f;

    p.on_start = &on_port_start;
    return p;
}();

dreamcomp::RegisterPort g_register(kInfo);

}  // namespace
