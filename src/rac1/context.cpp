// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Mateusz Kłysz
#include "rac1/context.hpp"

#include <string>

#include "jak/cpad.hpp"

namespace rac1 {

namespace {

// A button setting's value as the pad buttons held for it. R1 and R2 do the same, as Ratchet
// crouches on either.
PadButtons pad_buttons(const std::string& v) {
    using namespace jak::pad;
    const auto b = [](uint32_t any, uint32_t all) {
        return PadButtons{static_cast<uint16_t>(any), static_cast<uint16_t>(all)};
    };
    if (v == "r1r2x") return b(r1 | r2, x);
    if (v == "r1r2") return b(r1 | r2, 0);
    if (v == "r1x") return b(0, r1 | x);
    if (v == "r1") return b(0, r1);
    if (v == "l1") return b(0, l1);
    if (v == "r2") return b(0, r2);
    if (v == "l2") return b(0, l2);
    if (v == "r3") return b(0, r3);
    if (v == "circle") return b(0, circle);
    if (v == "square") return b(0, square);
    return {};
}

} // namespace

Context& ctx() {
    static Context c;
    return c;
}

void load_settings(openrac::Mod& m) {
    Settings& s = ctx().settings;
    const std::string button = m.setting<std::string>("board_button");
    s.toggle = button == "r2"     ? Toggle::r2
               : button == "l2r2" ? Toggle::l2r2
               : button == "down" ? Toggle::down
                                  : Toggle::up;
    s.keys.clear();
    const std::string keys = m.setting<std::string>("board_key");
    size_t start = 0;
    while (start <= keys.size()) {
        const size_t comma = keys.find(',', start);
        const int bind = openrac::bind_from_name(keys.substr(start, comma == std::string::npos ? comma : comma - start));
        if (bind != OPENRAC_BIND_NONE) s.keys.push_back(bind);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    s.trick = pad_buttons(m.setting<std::string>("trick_button"));
    s.grind = pad_buttons(m.setting<std::string>("grind_button"));
    s.grab = pad_buttons(m.setting<std::string>("grab_button"));
    s.trick_display = m.setting<bool>("trick_display");
    s.board_camera = m.setting<bool>("board_camera");
    s.heat_haze = m.setting<bool>("heat_haze");
    s.trace = m.setting<bool>("trace");
}

bool playing() { return mod().play_status().phase == OPENRAC_PLAY_PLAYING; }

void trace(const std::string& line) {
    if (settings().trace) mod().info(line);
}

openrac::gaddr hero_states(uint32_t offset) {
    // The hero record: Ratchet & Clank's g_hero (PAL D_0013F450, NTSC-U D_0013F350), Going
    // Commando's (PAL D_00189EA0, USA D_00189E20).
    if (ctx().rac2) return mod().relocate(ctx().pal ? 0x00189EA0u : 0x00189E20u) + 0x2294u + offset;
    return mod().relocate(ctx().pal ? 0x0013F450u : 0x0013F350u) + 0x2084u + offset;
}

openrac::gaddr gc_hero(uint32_t offset) { return mod().relocate(ctx().pal ? 0x00189EA0u : 0x00189E20u) + offset; }

openrac::gaddr hero_field(uint32_t offset) {
    if (ctx().rac2) return gc_hero(offset);
    return mod().relocate(ctx().pal ? 0x0013F450u : 0x0013F350u) + offset;
}

int32_t wrench_item() { return ctx().rac2 ? 10 : 8; }

bool board_unlocked() {
    if (ctx().rac2) return true;
    // The items the player owns, u8 by item id (PAL D_0013D5C8, NTSC-U D_0013D4C0); 30 is the Hoverboard.
    constexpr uint32_t kHoverboard = 30;
    const openrac::gaddr owned = mod().relocate(ctx().pal ? 0x0013D5C8u : 0x0013D4C0u);
    return mod().memory().read<uint8_t>(owned + kHoverboard) != 0;
}

const char* board_mesh() { return ctx().rac2 ? "assets/board-rac2.glb" : "assets/board.glb"; }

} // namespace rac1
