// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Mateusz Kłysz
#include "rac1/gc_hero.hpp"

namespace rac1::gc {

namespace {

// The states he may get on from. Everything else (rails 0x27-0x2A, the Swingshot 0x23-0x25,
// ledges 0x17-0x1A, water, hits, deaths, scenes and the ones not known yet) keeps him off.
bool free_state(int32_t s) {
    switch (s) {
    case 0x00: case 0x01: case 0x64:       // standing, L1 held
    case 0x02: case 0x03: case 0x62: case 0x63: // running, stopping
    case 0x04:                             // crouching
    case 0x06:                             // falling
    case 0x07: case 0x08: case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D: case 0x0E: case 0x0F:
    case 0x10: case 0x11: case 0x12:       // jumps (Long Jump, double jump, hover) and the landing
    case 0x13: case 0x14: case 0x15: case 0x1F: case 0x22: // wrench swings (ended as he gets on)
    case state::glide:
        return true;
    default:
        return false;
    }
}

// The control modes of those states: stand, run, air, jump, land, attack, crouch, glide.
bool free_mode(int32_t m) {
    return m == 0 || m == 1 || m == 2 || m == 4 || m == 5 || m == 6 || m == 12 || m == 16;
}

} // namespace

bool can_mount(const Hero& h) {
    // Upright: the Magneboots turn his down into a wall or a ceiling.
    return h.vehicle == 0 && h.down_z < -0.9f && free_state(h.state) && free_mode(h.mode);
}

bool on_foot(const Hero& h) { return !h.in_air && can_mount(h); }

Plain plain_state(bool in_air) {
    // The fall's own animation (10) as its state entry starts it; standing, the first idle (0).
    return in_air ? Plain{state::fall, mode::air, 10} : Plain{state::idle, mode::stand, 0};
}

Aim aim_points(const float pos[3], const float up[3], bool on_ground) {
    Aim a;
    for (int k = 0; k < 3; ++k) {
        a.body[k] = pos[k] + 0.7f * up[k];
        // On the ground the ground point is where he stands (the board's feet).
        a.aim[k] = on_ground ? pos[k] + 0.5f * up[k] : a.body[k];
    }
    return a;
}

Ring ring_step(int32_t index, int32_t count) {
    // A broken slot (out of range) starts the ring again, as no slot outside it is written.
    const int32_t i = index >= 0 && index < 32 ? index : 0;
    return Ring{(i + 1) % 32, count < 0 ? 1 : (count >= 32 ? 32 : count + 1)};
}

bool is_plain(int32_t s, bool in_air) { return s == (in_air ? state::fall : state::idle); }

} // namespace rac1::gc
