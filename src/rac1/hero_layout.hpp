// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Mateusz Kłysz
// The few fields of the hero record that a state change touches, in both games. The board writes
// them as the game's own state change does (rac1 hero_set_state, rac2 func_L03_002C6F08).
#pragma once

#include <cstdint>

namespace rac1 {

struct HeroLayout {
    uint32_t state;       // his state; step at +4, control mode at +8
    uint32_t last_state;  // the state and mode before the last change
    uint32_t last_mode;
    uint32_t last_timer;  // the state timer before the last change
    uint32_t prev_state;  // the state and mode before those
    uint32_t prev_mode;
    uint32_t state_timer; // frames in his state
    // The after-image trail (moby copies that follow him in a Thruster long jump): up to 4 copy
    // mobys, how many, and whether it is on. Every state change removes it.
    uint32_t trail;
    uint32_t trail_copies;
    uint32_t trail_count;
    uint32_t trail_on;
};

// Ratchet & Clank (rnc/hero/hero.h: state 0x2084, trail 0x1670).
constexpr HeroLayout kRac1Hero{0x2084, 0x2090, 0x2094, 0x2098, 0x209C, 0x20A0, 0x198,
                               0x1670, 0x120, 0x138, 0x13C};
// Going Commando (state block 0x2294, trail 0x18E0 as level_release_slot_list reads it).
constexpr HeroLayout kRac2Hero{0x2294, 0x22A0, 0x22A4, 0x22A8, 0x22AC, 0x22B0, 0x1B8,
                               0x18E0, 0x120, 0x148, 0x14C};

constexpr const HeroLayout& hero_layout(bool rac2) { return rac2 ? kRac2Hero : kRac1Hero; }

} // namespace rac1
