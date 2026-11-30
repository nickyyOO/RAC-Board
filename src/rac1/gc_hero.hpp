// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Mateusz Kłysz
// Going Commando's hero as the board sees him: which of his states he may get on the board from,
// and the plain state the ride holds him in. Its numbers differ from Ratchet & Clank's (its rail
// grind is 0x27, Ratchet & Clank's 0x28), so the board reads them here, not from rac1's table.
// Pure functions over a few fields of his record, so the tests can run them without the game.
#pragma once

#include <cstdint>

namespace rac1::gc {

// Fields of Going Commando's hero record (D_00189E20; PAL D_00189EA0), as offsets.
namespace field {
// his down (gravity), 3 floats: (0, 0, -1) unless a Magneboots wall holds him
constexpr uint32_t down_vector = 0x2C0;
constexpr uint32_t state_timer = 0x1B8;     // frames in his state
constexpr uint32_t state = 0x2294;          // his state (the state block's +0)
constexpr uint32_t step = 0x2298;           // its step
constexpr uint32_t mode = 0x229C;           // his control mode
constexpr uint32_t last_state = 0x22A0;     // the state and mode before the last change
constexpr uint32_t last_mode = 0x22A4;
constexpr uint32_t vehicle = 0x22B4;        // byte: something else drives him (Giant Clank, ships)
constexpr uint32_t gliding = 0x22B7;        // byte: the Heli-Pack or Thruster is out
constexpr uint32_t pack_spin = 0x22C2;      // byte: the pack's spin of a glide
constexpr uint32_t hover = 0x24D8;          // half: the Heli-Pack hover of a double jump
constexpr uint32_t glide_over = 0x231C;     // word: set as a glide ends; the pack folds away
// Where the enemies aim and look for him (his update's input and history step, func_L00_002B36E0
// and func_L00_002C2DE8): skipped while the board moves him, so kept here.
constexpr uint32_t position = 0x80;          // his place, 3 floats
constexpr uint32_t heading = 0x98;           // his turn about z
constexpr uint32_t aim_point = 0xD0;         // what aims at him: his middle, or over the ground
constexpr uint32_t body_point = 0xE0;        // his body, 0.7 over his feet
constexpr uint32_t ground_point = 0x2D0;     // the ground under him, while near it
constexpr uint32_t place_history = 0x1D90;   // his last 32 places (16 bytes each)
constexpr uint32_t heading_history = 0x233C; // his last 32 headings
constexpr uint32_t heading_index = 0x23BC;   // the next heading's slot, and how many there are
constexpr uint32_t heading_count = 0x23C0;
constexpr uint32_t place_index = 0x23C4;     // the next place's slot, and how many there are
constexpr uint32_t place_count = 0x23C8;
} // namespace field

// The states, as the game's state entry (func_L03_002C6F08) sets them up.
namespace state {
constexpr int32_t idle = 0x00;
constexpr int32_t fall = 0x06;
constexpr int32_t heli_hover = 0x11; // the double jump's hover on the Heli-Pack
constexpr int32_t grind = 0x27;      // on a rail with the Grind Boots
constexpr int32_t rail_turn = 0x3E;  // on a rail too: a grind goes back and forth between the two
constexpr int32_t glide = 0x30;      // the Heli-Pack's glide
} // namespace state

// Control modes (field::mode), as the state entry sets them.
namespace mode {
constexpr int32_t stand = 0;
constexpr int32_t air = 2;
} // namespace mode

// What the board reads of him.
struct Hero {
    int32_t state = 0;
    int32_t mode = 0;
    uint8_t vehicle = 0;
    float down_z = -1.0f;  // his down vector's height part
    bool in_air = false;   // frames off the ground (openrac_pose's AIRBORNE flag)
};

// Whether he may get on the board: only from free moves on foot (standing, running, crouching,
// jumping, falling, a glide, a wrench swing) and upright. Never from a rail, a swing, a ledge or
// pole, a wall the Magneboots hold him to, water, a vehicle, a hit, a death or a scene.
bool can_mount(const Hero& h);

// Whether he stands on the ground in a state he could get on from (want-to-board? needs the last
// such frame).
bool on_foot(const Hero& h);

// The plain state the ride holds him in: standing on the ground, falling in the air. What he did
// when he got on (a Long Jump, a glide) ends, so getting off never goes on with it.
struct Plain {
    int32_t state;
    int32_t mode;
    uint32_t seq; // the animation the game plays in it (the fall's, or the stand's)
};
Plain plain_state(bool in_air);

// Where the game's enemies aim at him, as his update's history step puts it: his body 0.7 over
// his feet; the aim point half a unit over the ground near it (under 4 units: on the board, on
// the ground), his body point otherwise. `up` is his up (his down vector turned round).
struct Aim {
    float body[3];
    float aim[3];
};
Aim aim_points(const float pos[3], const float up[3], bool on_ground);

// A slot of the 32-slot history rings: the next one, and the count after one more.
struct Ring {
    int32_t index;
    int32_t count;
};
Ring ring_step(int32_t index, int32_t count);

// Whether `state` is the plain one for the board's place (no write needed).
bool is_plain(int32_t state, bool in_air);

} // namespace rac1::gc
