// Alien Front Online (USA): port registration, widescreen projection patch, HUD rule,
// twin-stick / independent turret mouselook hooks, and startup hooks for dreamcomp.
// Game facts and disc survey: docs/findings/phase-00.md.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "dream/runtime/host_ext.h"
#include "dream/runtime/system.h"
#include "dreamcomp/hook.h"
#include "dreamcomp/port.h"
#include "dreamcomp/settings.h"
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

// Player vehicle offsets (verified against 1ST_READ.BIN USA V1.000):
constexpr std::uint32_t kVehTurretWorldYawOff = 1444u;
constexpr std::uint32_t kVehTurretInputOff = 1468u;
constexpr std::uint32_t kVehTurretYawVelOff = 1520u;
constexpr std::uint32_t kVehFlags1575Off = 1575u;
constexpr std::uint32_t kVehLockTimerOff = 8452u;
constexpr std::uint32_t kVehAutoDriveFlagOff = 8496u;
constexpr std::uint32_t kGameMgrAddr = 0x0C2A0380u;
constexpr std::uint32_t kGameMgrInputLockOff = 396u;
constexpr std::uint32_t kActiveTtlFrames = 12u;

struct TurretState {
    bool enabled = true;
    bool synced_mouse_to_stick = false;
    bool last_mouse_to_stick = true;
    std::uint32_t player_veh = 0;
    std::uint32_t guarded_veh = 0;
    std::uint32_t active_ttl = 0;
    bool physics_guard = false;
    std::int32_t pending_yaw_delta = 0;
};

TurretState g_turret;

bool is_valid_vehicle_ptr(std::uint32_t addr) noexcept {
    const std::uint32_t masked = addr & 0x1FFFFFFFu;
    return masked >= 0x0C000000u && masked <= 0x0CFFDD00u;
}

void sync_mouse_to_stick(bool enabled) noexcept {
    auto& hc = dream::host::host_controls();
    if (!hc.set_mouse_to_stick)
        return;
    const bool want_stick = !enabled;
    if (!g_turret.synced_mouse_to_stick || g_turret.last_mouse_to_stick != want_stick) {
        hc.set_mouse_to_stick(want_stick);
        g_turret.synced_mouse_to_stick = true;
        g_turret.last_mouse_to_stick = want_stick;
    }
}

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
    g_turret = TurretState{};
    g_turret.enabled = settings.get_bool("twin_stick_turret", true);
    sync_mouse_to_stick(false);
}

void on_port_vblank(dream::System&, dreamcomp::Settings& settings) {
    g_turret.enabled = settings.get_bool("twin_stick_turret", true);
    if (g_turret.active_ttl > 0) {
        --g_turret.active_ttl;
        if (g_turret.active_ttl == 0) {
            if (!g_turret.physics_guard)
                g_turret.player_veh = 0;
            g_turret.pending_yaw_delta = 0;
        }
    }
    sync_mouse_to_stick(g_turret.enabled && g_turret.active_ttl > 0);
}

const dreamcomp::PortInfo kInfo = [] {
    dreamcomp::PortInfo p;
    p.id = "alienfront";
    p.title = "Alien Front Online";
    p.players = 1;  // 1 local player per console (Maple Port A + VMU/Puru Puru/Microphone)
    p.show_mods = false;
    p.independent_aim = true;
    p.default_fps = "60";

    p.widescreen = &apply_widescreen;
    p.widescreen_anamorphic = true;
    p.max_aspect = kMaxAspect;

    // Clean starting HudRule for 2D overlay anchoring; refine with F2/F3 HUD editor and --dump-ta
    // once gameplay frames are captured.
    p.hud.enabled = true;
    p.hud.min_shared = 2;
    p.hud.overlay_z = 1000.0f;
    p.hud.full_width = 600.0f;
    p.hud.polygons = true;
    p.hud.packed_polygons_only = true;
    p.hud.backdrop_cover = 0.6f;
    p.hud.allow_edges = false;
    p.hud.clip_rects = true;

    p.on_start = &on_port_start;
    p.on_vblank = &on_port_vblank;
    return p;
}();

dreamcomp::RegisterPort g_register(kInfo);

}  // namespace

DC_HOOK_ENTRY(player_vehicle_input) {
    if (!g_turret.enabled)
        return false;

    const std::uint32_t veh = c.r[4];
    if (!is_valid_vehicle_ptr(veh))
        return false;
    if ((m.read8(veh + kVehFlags1575Off) & 0x80u) != 0u)
        return false;
    if (static_cast<std::int32_t>(m.read32(veh + kVehLockTimerOff)) > 0)
        return false;
    if (m.read32(veh + kVehAutoDriveFlagOff) != 0u)
        return false;
    if (m.read32(kGameMgrAddr + kGameMgrInputLockOff) != 0u)
        return false;

    const bool was_active = g_turret.active_ttl > 0;
    g_turret.player_veh = veh;
    g_turret.active_ttl = kActiveTtlFrames;
    sync_mouse_to_stick(true);

    auto& hc = dream::host::host_controls();
    if (hc.consume_aim) {
        const auto aim = hc.consume_aim();
        if (was_active) {
            float delta = 0.0f;
            if (aim.mouse_aim_active && aim.mouse_dx != 0.0f) {
                const float bams_per_px =
                    10.0f +
                    (static_cast<float>(std::clamp(aim.mouse_sensitivity, 1, 100)) / 100.0f) *
                        80.0f;
                delta -= aim.mouse_dx * bams_per_px;
            }
            if (aim.rstick_x != 0.0f) {
                const float rx = std::clamp(aim.rstick_x, -1.0f, 1.0f);
                const float curved = rx * (0.4f + 0.6f * std::fabs(rx));
                delta -= curved * 520.0f;
            }
            g_turret.pending_yaw_delta += static_cast<std::int32_t>(std::lround(delta));
        }
    }

    dreamcomp::write_f32(m, veh + kVehTurretInputOff, 0.0f);
    return false;
}

DC_HOOK_ENTRY(vehicle_physics_tick) {
    if (!g_turret.enabled || g_turret.active_ttl == 0 || g_turret.physics_guard)
        return false;

    const std::uint32_t veh = c.r[4];
    if ((veh & 0x1FFFFFFFu) != (g_turret.player_veh & 0x1FFFFFFFu) || !is_valid_vehicle_ptr(veh))
        return false;

    const std::uint8_t flags = m.read8(veh + kVehFlags1575Off);
    if ((flags & 0x80u) == 0u) {
        g_turret.guarded_veh = veh;
        g_turret.physics_guard = true;
        m.write8(veh + kVehFlags1575Off, static_cast<std::uint8_t>(flags | 0x80u));

        if (g_turret.pending_yaw_delta != 0) {
            const std::int32_t cur_turret =
                static_cast<std::int32_t>(m.read32(veh + kVehTurretWorldYawOff));
            m.write32(veh + kVehTurretWorldYawOff,
                      static_cast<std::uint32_t>(cur_turret + g_turret.pending_yaw_delta));
            g_turret.pending_yaw_delta = 0;
        }
        m.write32(veh + kVehTurretYawVelOff, 0u);
    }
    return false;
}

DC_HOOK_EXIT(vehicle_integrate) {
    if (g_turret.physics_guard &&
        (c.r[4] & 0x1FFFFFFFu) == (g_turret.guarded_veh & 0x1FFFFFFFu)) {
        m.write32(c.r[4] + kVehTurretYawVelOff, 0u);
    }
}

DC_HOOK_EXIT(vehicle_physics_tick) {
    if (g_turret.physics_guard) {
        if (is_valid_vehicle_ptr(g_turret.guarded_veh)) {
            const std::uint8_t cur = m.read8(g_turret.guarded_veh + kVehFlags1575Off);
            m.write8(g_turret.guarded_veh + kVehFlags1575Off,
                     static_cast<std::uint8_t>(cur & ~0x80u));
        }
        g_turret.guarded_veh = 0;
        g_turret.physics_guard = false;
        if (g_turret.active_ttl == 0)
            g_turret.player_veh = 0;
    }
}
