// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Mateusz Kłysz
// Going Commando's hero states (rac1/gc_hero.*): where he may get on the board, and the plain
// state the ride holds him in so that getting off never goes on with what he did before.
#include "check.hpp"
#include "rac1/gc_hero.hpp"

using namespace rac1::gc;

namespace {

Hero hero(int32_t s, int32_t m) {
    Hero h;
    h.state = s;
    h.mode = m;
    return h;
}

} // namespace

int main() {
    // Free moves on foot get on: standing, running, crouching, jumping, falling, gliding, a swing.
    CHECK(can_mount(hero(0x00, 0)));
    CHECK(can_mount(hero(0x02, 1)));
    CHECK(can_mount(hero(0x04, 12)));
    CHECK(can_mount(hero(0x07, 4)));
    CHECK(can_mount(hero(0x10, 4)));
    CHECK(can_mount(hero(0x06, 2)));
    CHECK(can_mount(hero(state::heli_hover, 4)));
    CHECK(can_mount(hero(state::glide, 16)));
    CHECK(can_mount(hero(0x13, 6)));

    // Bug: the board came out on a rail. The rail grind and its jumps (mode 15) keep him off.
    CHECK(!can_mount(hero(state::grind, 15)));
    CHECK(!can_mount(hero(0x28, 15)));
    CHECK(!can_mount(hero(0x29, 15)));
    CHECK(!can_mount(hero(0x2A, 15)));
    CHECK(!can_mount(hero(state::rail_turn, 15)));
    // So do the Swingshot's swing (mode 13), ledges and poles (mode 3), hits and deaths.
    CHECK(!can_mount(hero(0x24, 13)));
    CHECK(!can_mount(hero(0x18, 3)));
    CHECK(!can_mount(hero(0x16, 7)));
    CHECK(!can_mount(hero(0x77, 10)));
    // And any state not known to be free, even in a free mode.
    CHECK(!can_mount(hero(0x35, 0)));
    // A free state in a mode it never has (a state left half set up) stays off too.
    CHECK(!can_mount(hero(0x00, 15)));
    // A vehicle (Giant Clank, ships) drives him.
    Hero h = hero(0x00, 0);
    h.vehicle = 2;
    CHECK(!can_mount(h));
    // On a Magneboots wall his down is not straight down.
    h = hero(0x02, 1);
    h.down_z = 0.0f;
    CHECK(!can_mount(h));
    h.down_z = 1.0f;
    CHECK(!can_mount(h));

    // want-to-board? counts only the ground of a free state.
    h = hero(0x00, 0);
    CHECK(on_foot(h));
    h.in_air = true;
    CHECK(!on_foot(h));
    CHECK(!on_foot(hero(state::grind, 15))); // on a rail is not on foot

    // Bug: a Long Jump went on after the ride. Got on in the air he falls; on the ground he stands.
    const Plain air = plain_state(true);
    CHECK(air.state == state::fall);
    CHECK(air.mode == mode::air);
    CHECK(air.seq == 10);
    const Plain ground = plain_state(false);
    CHECK(ground.state == state::idle);
    CHECK(ground.mode == mode::stand);
    CHECK(ground.seq == 0);
    // The Long Jump, the hover and the glide are never plain: the ride writes them over.
    CHECK(!is_plain(0x10, true));
    CHECK(!is_plain(state::heli_hover, true));
    CHECK(!is_plain(state::glide, true));
    CHECK(is_plain(state::fall, true));
    CHECK(!is_plain(state::fall, false)); // landed: standing, not a fall
    CHECK(is_plain(state::idle, false));

    // Bug: enemies shot at where he got on. The points they aim at follow where the board put him:
    // his body 0.7 over his feet, the aim point half a unit over the ground.
    const float pos[3] = {310.9f, 247.4f, 125.3f};
    const float up[3] = {0.0f, 0.0f, 1.0f};
    Aim a = aim_points(pos, up, true);
    CHECK_NEAR(a.body[0], 310.9f, 1e-4);
    CHECK_NEAR(a.body[1], 247.4f, 1e-4);
    CHECK_NEAR(a.body[2], 126.0f, 1e-4);
    CHECK_NEAR(a.aim[2], 125.8f, 1e-4);
    CHECK_NEAR(a.aim[0], 310.9f, 1e-4);
    // In the air the aim point is his body.
    a = aim_points(pos, up, false);
    CHECK_NEAR(a.aim[2], a.body[2], 1e-6);
    // Along his up, not the world's.
    const float side[3] = {1.0f, 0.0f, 0.0f};
    a = aim_points(pos, side, false);
    CHECK_NEAR(a.body[0], 311.6f, 1e-4);
    CHECK_NEAR(a.body[2], 125.3f, 1e-4);
    // The history rings: each frame the next slot, wrapping at 32; the count stops at 32.
    Ring r = ring_step(0, 0);
    CHECK(r.index == 1 && r.count == 1);
    r = ring_step(31, 32);
    CHECK(r.index == 0 && r.count == 32);
    r = ring_step(5, 31);
    CHECK(r.index == 6 && r.count == 32);
    r = ring_step(-3, 7); // never a slot outside the ring
    CHECK(r.index == 1 && r.count == 8);
    r = ring_step(40, 7);
    CHECK(r.index == 1);

    TEST_MAIN_END();
}
