// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Mateusz Kłysz
// A combo's points are its own: a flushed combo leaves nothing behind for the next one, so a plain
// jump gives no points and a trick after it is worth the same every time.
#include "board_fakes.hpp"
#include "check.hpp"

using namespace jak;

namespace {
struct Fx : fake::Fx {
    int ends = 0;
    void combo_end() override { ends++; }
};
} // namespace

int main() {
    Target t;
    fake::Io io;
    Fx fx;
    BoardRuntime rt;
    t.effects = &fx;
    attach(t, rt, io);

    // A grind first: its points sit in the list's first entry.
    add_to_trick_list(t, BoardTricks::board_rail, 250.0f);
    flush_trick_list(t);
    CHECK(io.flushed == 250.0f);
    CHECK(fx.ends == 1);

    // A plain jump and a landing: no points, no combo.
    io.flushed = 0.0f;
    add_to_trick_list(t, BoardTricks::board_jump, 0.0f);
    flush_trick_list(t);
    CHECK(io.flushed == 0.0f);
    CHECK(fx.ends == 1);

    // A jump and a flip, three times over: 500 each time, never more.
    for (int i = 0; i < 3; i++) {
        fx.tricks.clear();
        add_to_trick_list(t, BoardTricks::board_jump, 0.0f);
        add_to_trick_list(t, BoardTricks::board_flip, 500.0f);
        CHECK(fx.tricks.size() == 1 && fx.tricks[0].second == 500.0f);
        flush_trick_list(t);
        CHECK(io.flushed == 500.0f);
    }
    CHECK(fx.ends == 4);

    // A bail loses the combo and its points too.
    add_to_trick_list(t, BoardTricks::board_method, 500.0f);
    drop_trick_list(t);
    io.flushed = 0.0f;
    add_to_trick_list(t, BoardTricks::board_jump, 0.0f);
    flush_trick_list(t);
    CHECK(io.flushed == 0.0f);
    TEST_MAIN_END();
}
