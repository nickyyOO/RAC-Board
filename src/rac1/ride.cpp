// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Mateusz Kłysz
#include "rac1/ride.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "board/board.hpp"
#include "board/core.hpp"
#include "board/runtime.hpp"
#include "jak/collide/collide.hpp"
#include "jak/math/math.hpp"
#include "jak/movement.hpp"
#include "jak/target.hpp"
#include "rac1/anim/ride_pose.hpp"
#include "rac1/context.hpp"
#include "rac1/convert.hpp"
#include "rac1/fx/effects.hpp"
#include "rac1/gc_hero.hpp"
#include "rac1/hero_layout.hpp"
#include "rac1/interaction.hpp"
#include "rac1/manual.hpp"
#include "rac1/pad.hpp"
#include "rac1/camera.hpp"
#include "rac1/world/ground.hpp"
#include "rac1/world/hand.hpp"
#include "rac1/world/rails.hpp"
#include "rac1/world/world.hpp"

namespace rac1 {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kTwoPi = 6.2831853f;

struct Ride {
    std::unique_ptr<jak::Target> t;
    std::unique_ptr<jak::BoardRuntime> rt;
    uint32_t loads = 0; // play_status().loads as the ride started
    jak::StateId traced = jak::StateId::none;
    RideAnimator look;
    float last_yaw = 0.0f;
    float last_vel[3] = {};
    bool has_yaw = false;
    float shown[3] = {};  // where Ratchet was put last frame
    bool has_shown = false;
    float pose_in = 0.0f; // how far the riding pose has blended in (0 to 1)
    int32_t held_item = -1; // the item in his hand, as the hand's pieces were last found for
    int hand_search = 0;    // frames left to look for a new item's pieces
    float spin_hold = 0.0f;  // how far the spin's grab of the board has blended in (0 to 1)
    float spin_lead = 0.0f;  // the upper body's lead into the spin (radians)
    float last_spin = 0.0f;
    float spin_time = 0.0f;  // the grab loop's frame clock
    // A spin's end, eased: Jak's board stops its twist and takes the facing in one frame (a jump in
    // how he is drawn); the drawn turn carries on from where it was and settles on the new facing.
    float spin_carry = 0.0f;   // radians the drawn spin still differs from the board's
    float spin_carry_v = 0.0f; // its speed (radians a second)
    float drawn_turn = 0.0f;   // his drawn facing last frame (heading + spin + carry)
    float drawn_rate = 0.0f;   // how fast that turned (radians a second)
    bool spinning = false;     // the board's twist was on last frame
    // The animation Ratchet had as he got on, the one his state (kept through the ride) plays.
    uint32_t start_seq = 0;
    float start_speed = 1.0f;
};
Ride g_ride;
World g_world;
int g_board_prop = -1;
float g_board_nose[2] = {1.0f, 0.0f}; // where the board's nose points, flat, as drawn last
// The trick guide: a faint ring under him in the air with a pointer at the board's nose, and a dot
// where he is going, so a spin is easier to end facing the way he travels (and land the boost).
int g_guide_prop = -1;
int g_guide_dot = -1;
float g_guide_alpha = 0.0f;

// The riding pose eased in as he gets on and out after he gets off, over these seconds, so his body
// does not jump between the game's animation and the board's pose.
constexpr float kPoseIn = 0.2f;
constexpr float kPoseOut = 0.3f;
std::vector<openrac_joint_offset> g_last_offsets; // the riding pose's last frame
float g_pose_out = 0.0f;                         // seconds of easing out left

// The offsets `w` of the way from none (0) to all of them (1): rotations along the shorter arc,
// translations in a line.
std::vector<openrac_joint_offset> scaled(std::vector<openrac_joint_offset> js, float w) {
    const float e = w * w * (3.0f - 2.0f * w);
    for (openrac_joint_offset& j : js) {
        float* q = j.rotation;
        const float s = q[3] < 0.0f ? -1.0f : 1.0f; // the identity's side
        float n = 0.0f;
        for (int k = 0; k < 4; ++k) {
            q[k] = (k == 3 ? 1.0f - e : 0.0f) + e * s * q[k];
            n += q[k] * q[k];
        }
        n = n > 1e-12f ? 1.0f / std::sqrt(n) : 1.0f;
        for (int k = 0; k < 4; ++k) q[k] *= n;
        for (float& v : j.translation) v *= e;
    }
    return js;
}

// What want-to-board? reads off a board-info that outlives the ride: the last frame on the board,
// whether there was a ride yet, and the last frame Ratchet stood on the ground since.
jak::TimeFrame g_board_time = 0;
bool g_rode = false;
jak::TimeFrame g_ground_time = 0;

// ---- Ratchet's states (HeroStateId, Lombyte's rnc/hero/hero_state.h) as Jak II's focus ----
bool hero_on_ground(int s) {
    switch (s) {
    case 0x00: case 0x01: case 0x02: case 0x03: case 0x04: case 0x08: case 0x13: case 0x14: case 0x15:
    case 0x17: case 0x1D: case 0x1E: case 0x1F: case 0x20: case 0x21: case 0x23: case 0x27: case 0x2E:
    case 0x2F: case 0x30: case 0x31: case 0x32: case 0x40: case 0x41: case 0x59: case 0x5F: case 0x63:
    case 0x72: case 0x73: case 0x79:
        return true;
    default:
        return false;
    }
}
bool hero_in_air(int s) {
    return (s >= 0x06 && s <= 0x11 && s != 0x08) || s == 0x22 || s == 0x2D;
}
// The focus bits that keep Jak off the board (want-to-board?) for a state he cannot get on from.
uint64_t hero_focus(int s) {
    if (s == kHeroScriptedStand) return jak::focus::grabbed; // on the ground, but the game's to steer
    if (hero_on_ground(s) || hero_in_air(s) || s == 0x12 || (s >= 0x33 && s <= 0x37)) return 0; // water: water_flags
    switch (s) {
    case 0x16: case 0x3C: case 0x46: case 0x56: case 0x5D: case 0x75: case 0x76:
        return jak::focus::hit;
    case 0x18: case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x4A: case 0x4B: case 0x4C: case 0x4D: case 0x4E:
        return jak::focus::edge_grab;
    case 0x3E: case 0x6B: case 0x6C: case 0x6D: case 0x6E: case 0x6F:
        return jak::focus::board; // the game's own hoverboard
    case 0x3D: case 0x47: case 0x57: case 0x62: case 0x64: case 0x6A: case 0x77: case 0x7C: case 0x7D: case 0x7F:
    case 0x80: case 0x82:
        return jak::focus::dead;
    default:
        if (s >= 0x43 && s <= 0x62) return jak::focus::pilot; // Clank and Giant Clank
        return jak::focus::grabbed; // grinds, swings, ladders, cranks, paths, scenes
    }
}

// Going Commando's hero, as gc_hero.hpp reads him.
gc::Hero read_gc_hero(const openrac_pose& pose) {
    const openrac::Memory mem = mod().memory();
    gc::Hero h;
    h.state = mem.read<int32_t>(gc_hero(gc::field::state));
    h.mode = mem.read<int32_t>(gc_hero(gc::field::mode));
    h.vehicle = mem.read<uint8_t>(gc_hero(gc::field::vehicle));
    h.down_z = mem.read<float>(gc_hero(gc::field::down_vector + 8));
    h.in_air = (pose.flags & OPENRAC_POSE_AIRBORNE) != 0;
    return h;
}

// The camera's rotation for read-pad: forward from the game's camera to the hero, flat.
jak::Mat camera_matrix(const float hero[3], float hero_yaw) {
    float fx = std::cos(hero_yaw), fy = std::sin(hero_yaw);
    float cam[3];
    if (camera_eye(cam) || mod().camera_position(cam)) {
        const float dx = hero[0] - cam[0], dy = hero[1] - cam[1];
        const float len = std::sqrt(dx * dx + dy * dy);
        if (len > 0.01f) {
            fx = dx / len;
            fy = dy / len;
        }
    }
    // read-pad turns stick right into minus row 0 (Jak II's camera x points left), so row 0 is the
    // game's left: up x forward, (-fy, fx, 0).
    jak::Mat m;
    jak::matrix_identity(m);
    m.v[0] = jak::Vec{-fy, 0.0f, fx, 0.0f};
    m.v[1] = jak::Vec{0.0f, 1.0f, 0.0f, 0.0f};
    m.v[2] = jak::Vec{fx, 0.0f, fy, 0.0f};
    return m;
}

float board_spin();
void hold_plain_state(bool in_air);
void keep_aim_and_history(bool on_ground);

// An angle wrapped to (-pi, pi].
float wrap_pi(float a) {
    while (a > kPi) a -= kTwoPi;
    while (a <= -kPi) a += kTwoPi;
    return a;
}

// Ratchet's own touch on the spin (Jak spins stiff in his jump pose): as the board turns he crouches
// and reaches down to hold its nose (the nosegrab's loop, blended in by the spin's speed), and his
// shoulders and head lead into the turn. Only his look: the board's logic is Jak's.
void spin_pose(MixPose& mixed, float& upper, float dt) {
    if (dt <= 0.0f) return;
    const float spin = board_spin();
    float d = spin - g_ride.last_spin;
    while (d > kPi) d -= kTwoPi;
    while (d < -kPi) d += kTwoPi;
    g_ride.last_spin = spin;
    const float rate = spin != 0.0f ? d / dt : 0.0f; // radians a second
    const float want = std::clamp(std::fabs(rate) / 6.0f, 0.0f, 1.0f);
    const float a = 1.0f - std::exp(-dt / (want > g_ride.spin_hold ? 0.08f : 0.2f));
    g_ride.spin_hold += a * (want - g_ride.spin_hold);
    g_ride.spin_lead += a * (std::clamp(0.06f * rate, -0.45f, 0.45f) - g_ride.spin_lead);
    upper += g_ride.spin_lead;
    if (g_ride.spin_hold < 0.01f) return;
    static const Clip* grab = find_clip(jak::AnimId::jakb_board_nosegrab_loop);
    if (!grab) return;
    static MixPose held;
    sample(*grab, std::fmod(g_ride.spin_time += dt * 30.0f, static_cast<float>(grab->frames - 1)), held);
    blend(mixed, held, 0.75f * g_ride.spin_hold);
}

void advance_clock(jak::Target& t) {
    t.clock.old_frame_counter = ctx().clock;
    t.clock.frame_counter = ctx().clock;
    t.real_frame_counter += frame_ticks();
    jak::update_rates(t, 1.0f);
}

// The board's spin (its main joint's twist) turns him with it; Jak's y turn is the game's z turn the
// other way (the axes' mirror).
float board_spin() {
    const jak::BoardRuntime& rt = *g_ride.rt;
    return rt.main.mode == jak::JointModMode::rotate ? -rt.main.twist_y * (kTwoPi / 65536.0f) : 0.0f;
}

// Turns `v` by the unit quaternion `q` (x, y, z, w).
void qrot(const float q[4], const float v[3], float out[3]) {
    // v + 2w (u x v) + 2 u x (u x v)
    const float u[3] = {q[0], q[1], q[2]};
    const float c1[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
    const float c2[3] = {u[1] * c1[2] - u[2] * c1[1], u[2] * c1[0] - u[0] * c1[2], u[0] * c1[1] - u[1] * c1[0]};
    for (int k = 0; k < 3; ++k) out[k] = v[k] + 2.0f * (q[3] * c1[k] + c2[k]);
}

// How far the board is open (0 folded, 1 under his feet), from the frame of its own skeleton's
// open or close animation.
float board_open(const jak::BoardRuntime& rt) {
    const jak::BoardProcess& b = rt.board_proc;
    if (!b.alive || b.state == jak::BoardProcState::hidden) return 0.0f;
    const jak::JointControl& jc = b.skel;
    const int n = static_cast<int>(std::min<uint32_t>(jc.active_channels, jak::JointControl::kAllocated));
    if (n <= 0) return 0.0f;
    // The channel pushed last is the one playing; the one under it blends out in 0.1 s.
    const jak::JointControlChannel& ch = jc.channel[n - 1];
    const float last = static_cast<float>(jak::anim_info(ch.frame_group).num_frames - 1);
    const float f = last > 0.0f ? std::clamp(ch.frame_num / last, 0.0f, 1.0f) : 1.0f;
    if (ch.frame_group == jak::AnimId::board_open) return f;
    if (ch.frame_group == jak::AnimId::board_close) return 1.0f - f;
    return 0.0f;
}

bool grounded(jak::StateId st) {
    using jak::StateId;
    return st == StateId::target_board_stance || st == StateId::target_board_duck_stance ||
           st == StateId::target_board_hit_ground || st == StateId::target_board_turn_to ||
           st == StateId::target_board_ride_edge || st == StateId::target_board_start ||
           st == StateId::target_board_get_on || st == StateId::target_board_get_off;
}

// Going Commando poses what he wears on his head (the helmets) from his neck (joint 7), not his
// head (8): the head's turn goes onto the neck, so the head and the helmet turn together.
void fold_head_into_neck(std::vector<openrac_joint_offset>& offsets) {
    static constexpr uint32_t kNeck = 7, kHead = 8; // static, so MSVC lambdas can use them
    const auto head = std::find_if(offsets.begin(), offsets.end(), [](const auto& o) { return o.joint == kHead; });
    if (head == offsets.end()) return;
    const openrac_joint_offset h = *head;
    offsets.erase(head);
    auto neck = std::find_if(offsets.begin(), offsets.end(), [](const auto& o) { return o.joint == kNeck; });
    if (neck == offsets.end()) {
        openrac_joint_offset n{};
        n.joint = kNeck;
        n.rotation[3] = 1.0f;
        offsets.push_back(n);
        neck = offsets.end() - 1;
    }
    const float* a = neck->rotation;
    const float* b = h.rotation;
    const float q[4] = {a[3] * b[0] + b[3] * a[0] + (a[1] * b[2] - a[2] * b[1]),
                        a[3] * b[1] + b[3] * a[1] + (a[2] * b[0] - a[0] * b[2]),
                        a[3] * b[2] + b[3] * a[2] + (a[0] * b[1] - a[1] * b[0]),
                        a[3] * b[3] - (a[0] * b[0] + a[1] * b[1] + a[2] * b[2])};
    std::copy(q, q + 4, neck->rotation);
}

// A manual: he and the board lean back together (joint 0 and show_board turn about his feet); he is
// lifted and moved back so that the board's tail stays where it was, on the ground.
void lean_on_tail(openrac_pose& pose, float yaw) {
    const float a = manual().tilt();
    if (a == 0.0f) return;
    constexpr float kHalfBoard = 0.55f; // half the board's length (tools/make_board.py)
    const float rise = kHalfBoard * std::sin(a), back = kHalfBoard * (1.0f - std::cos(a));
    pose.position[0] -= back * std::cos(yaw);
    pose.position[1] -= back * std::sin(yaw);
    pose.position[2] += rise;
}

// The manual's lean as his root's turn: about his left (y) through his feet, after the spin.
void lean_root(std::vector<openrac_joint_offset>& offsets) {
    const float a = manual().tilt();
    if (a == 0.0f) return;
    auto root = std::find_if(offsets.begin(), offsets.end(), [](const auto& o) { return o.joint == 0; });
    if (root == offsets.end()) {
        openrac_joint_offset r{};
        r.rotation[3] = 1.0f;
        offsets.push_back(r);
        root = offsets.end() - 1;
    }
    const float* q = root->rotation;
    const float s = std::sin(0.5f * a), c = std::cos(0.5f * a);
    // q times (0, s, 0, c)
    const float out[4] = {q[0] * c - q[2] * s, q[1] * c + q[3] * s, q[2] * c + q[0] * s, q[3] * c - q[1] * s};
    std::copy(out, out + 4, root->rotation);
}

// Ratchet's body: his place and heading, held in his standing pose, the riding pose over it.
void show_ratchet(openrac_pose& pose, float yaw, bool last) {
    const jak::Target& t = *g_ride.t;
    to_game_point(drawn_trans(t), pose.position);
    pose.rotation[0] = 0.0f;
    pose.rotation[1] = 0.0f;
    pose.rotation[2] = yaw;
    lean_on_tail(pose, yaw);
    to_game_dir(t.control.transv, pose.velocity);
    for (float& v : pose.velocity) v /= kUnit;
    // Held in his standing pose under the riding one; on the last frame, back to the animation of
    // the state the game goes on in, blended in by the game as the riding pose eases out.
    pose.seq = last ? g_ride.start_seq : 0;
    pose.frame = 0;
    pose.anim_speed = last ? g_ride.start_speed : 1.0f;
    // For the game's camera: on the ground or in the air, as the board is.
    pose.flags = (t.control.status & jak::cstat::on_surface) || grounded(g_ride.rt->state) ? OPENRAC_POSE_ON_GROUND
                                                                                         : OPENRAC_POSE_IN_AIR;
    std::copy(pose.position, pose.position + 3, g_ride.shown);
    g_ride.has_shown = true;

    const float dt = frame_seconds();
    const float spin = board_spin();
    const bool spin_ended = g_ride.has_yaw && g_ride.spinning && spin == 0.0f;
    if (spin_ended) {
        // The turn goes on at the speed it had, from where it was drawn.
        g_ride.spin_carry_v = g_ride.drawn_rate;
        g_ride.spin_carry = wrap_pi(g_ride.drawn_turn + g_ride.drawn_rate * dt - yaw);
    } else if (dt > 0.0f && (g_ride.spin_carry != 0.0f || g_ride.spin_carry_v != 0.0f)) {
        // A critically damped spring back to the board's facing (about 0.2 s), stepped exactly.
        constexpr float w = 25.0f;
        const float x0 = g_ride.spin_carry, v0 = g_ride.spin_carry_v, e = std::exp(-w * dt);
        g_ride.spin_carry = (x0 + (v0 + w * x0) * dt) * e;
        g_ride.spin_carry_v = (v0 - w * (v0 + w * x0) * dt) * e;
        if (std::fabs(g_ride.spin_carry) < 1e-4f && std::fabs(g_ride.spin_carry_v) < 1e-3f) {
            g_ride.spin_carry = g_ride.spin_carry_v = 0.0f;
        }
    }
    const float drawn = yaw + spin + g_ride.spin_carry;
    g_ride.drawn_rate = g_ride.has_yaw && dt > 0.0f ? wrap_pi(drawn - g_ride.drawn_turn) / dt : 0.0f;
    g_ride.drawn_turn = drawn;
    g_ride.spinning = spin != 0.0f;
    float rate = 0.0f;
    // (The heading's one-frame jump at a spin's end is not a turn: no lean for it.)
    if (g_ride.has_yaw && !spin_ended) {
        rate = wrap_pi(yaw - g_ride.last_yaw) / dt;
    }
    // How the board moves, in his heading's frame, for the secondary motion.
    Motion motion;
    const float c = std::cos(yaw), s = std::sin(yaw);
    const float* v = pose.velocity;
    float acc[3] = {};
    if (g_ride.has_yaw) {
        for (int k = 0; k < 3; ++k) acc[k] = (v[k] - g_ride.last_vel[k]) / dt;
    }
    motion.speed = std::sqrt(v[0] * v[0] + v[1] * v[1]);
    motion.accel_fwd = acc[0] * c + acc[1] * s;
    motion.accel_side = -acc[0] * s + acc[1] * c;
    motion.vz = v[2];
    motion.az = acc[2];
    motion.yaw_rate = rate;
    motion.grounded = grounded(g_ride.rt->state);
    std::copy(v, v + 3, g_ride.last_vel);
    g_ride.last_yaw = yaw;
    g_ride.has_yaw = true;

    // Ratchet's clips, mixed as the board's logic plays Jak's.
    static MixPose mixed;
    mix(g_ride.rt->skel, mixed);
    const jak::BoardRuntime& rt = *g_ride.rt;
    float upper = rt.upper_body.mode == jak::JointModMode::rotate ? -rt.upper_body.twist_y * (kTwoPi / 65536.0f)
                                                                   : 0.0f;
    spin_pose(mixed, upper, dt);
    g_ride.look.update(mixed, motion, spin + g_ride.spin_carry, upper, dt);
    const std::vector<JointOut> js = g_ride.look.joints();
    std::vector<openrac_joint_offset> offsets(js.size());
    for (size_t i = 0; i < js.size(); ++i) {
        offsets[i].joint = js[i].joint;
        std::memcpy(offsets[i].rotation, js[i].q, sizeof js[i].q);
        std::memcpy(offsets[i].translation, js[i].t, sizeof js[i].t);
    }
    if (ctx().rac2) fold_head_into_neck(offsets);
    lean_root(offsets);
    g_last_offsets = offsets;
    g_ride.pose_in = std::min(1.0f, g_ride.pose_in + dt / kPoseIn);
    // The joints first: what he wears on his head (Going Commando's helmets) is posed from them as
    // hero_set_pose shows him, so the other way round it trailed his head by a frame.
    mod().hero_set_joints(g_ride.pose_in < 1.0f ? scaled(offsets, g_ride.pose_in) : offsets);
    mod().hero_set_pose(pose);
    // Standing while the board is on the ground, falling in the air, so getting off goes on from
    // one of them.
    hold_plain_state((pose.flags & OPENRAC_POSE_IN_AIR) != 0);
    if (ctx().rac2) keep_aim_and_history((pose.flags & OPENRAC_POSE_ON_GROUND) != 0);
}

// The board: where the clip has it (its turn and place in his model space: x his heading, y his
// left, z up), turned with him by the spin, then into the game's axes. The mesh is y-up with its
// nose on +z (tools/make_board.py); its x is mirrored so the matrix keeps its handedness (the board
// is the same both sides).
void show_board(const openrac_pose& pose, float yaw) {
    const float scale = pose.scale > 0.0f ? pose.scale : 1.0f;
    const float* p = pose.position;
    const float f[3] = {std::cos(yaw), std::sin(yaw), 0.0f}, l[3] = {-std::sin(yaw), std::cos(yaw), 0.0f};
    const float u[3] = {0.0f, 0.0f, 1.0f};
    const float* bt = g_ride.look.pose().board;
    const float bq[4] = {bt[kQx], bt[kQy], bt[kQz], bt[kQw]};
    // The body turns by the conjugate of its root's spin (see RideAnimator::joints): so does the board.
    const float hs = -0.5f * g_ride.look.spin();
    const float sq[4] = {0.0f, 0.0f, std::sin(hs), std::cos(hs)};
    // The board's open and close (Jak II's board-open / board-close on its own skeleton): it grows
    // from folded as it opens, and folds back the same way.
    constexpr float kFolded = 0.35f;
    const float open = board_open(*g_ride.rt);
    const float k = open * open * (3.0f - 2.0f * open);
    const float size = kFolded + (1.0f - kFolded) * k;
    const auto to_game = [&](const float v[3], float out[3]) {
        float a[3];
        qrot(sq, v, a);
        for (int c = 0; c < 3; ++c) out[c] = a[0] * f[c] + a[1] * l[c] + a[2] * u[c];
    };
    // A manual: the nose up, turned about his left (y) through his feet as he is (lean_root).
    const float tc = std::cos(manual().tilt()), ts = std::sin(manual().tilt());
    const auto lean = [&](float v[3]) {
        const float x = v[0], z = v[2];
        v[0] = x * tc - z * ts;
        v[2] = x * ts + z * tc;
    };
    const float nose_m[3] = {1.0f, 0.0f, 0.0f}, left_m[3] = {0.0f, 1.0f, 0.0f}, up_m[3] = {0.0f, 0.0f, 1.0f};
    float nose[3], left[3], up[3], o[3];
    qrot(bq, nose_m, o);
    lean(o);
    to_game(o, nose);
    qrot(bq, left_m, o);
    lean(o);
    to_game(o, left);
    qrot(bq, up_m, o);
    lean(o);
    to_game(o, up);
    float place[3] = {bt[kPx] * scale, bt[kPy] * scale, bt[kPz] * scale};
    lean(place);
    to_game(place, o);
    const float mat[16] = {size * left[0], size * left[1], size * left[2], 0.0f,
                           size * up[0],   size * up[1],   size * up[2],   0.0f,
                           size * nose[0], size * nose[1], size * nose[2], 0.0f,
                           p[0] + o[0],    p[1] + o[1],    p[2] + o[2],    1.0f};
    if (g_board_prop < 0 || !mod().prop_pose(g_board_prop, mat)) {
        // None yet, or gone with its level: a new one.
        g_board_prop = mod().prop_create(board_mesh());
        trace("board prop " + std::to_string(g_board_prop));
        if (g_board_prop >= 0) mod().prop_pose(g_board_prop, mat);
    }
    if (g_board_prop >= 0) mod().prop_hide(g_board_prop, false);
    // A manual: sparks where the tail scrapes the ground.
    if (manual().active()) {
        constexpr float kTail = 0.5f; // from the board's middle to its tail (tools/make_board.py)
        float tail[3];
        for (int c = 0; c < 3; ++c) tail[c] = p[c] + o[c] - kTail * size * nose[c];
        tail[2] -= 0.12f; // its underside
        effects().manual_sparks(tail, yaw);
    }
    const float nl = std::sqrt(nose[0] * nose[0] + nose[1] * nose[1]);
    if (nl > 0.2f) g_board_nose[0] = nose[0] / nl, g_board_nose[1] = nose[1] / nl;
}

// A flat prop of the guide (`id`, made from `mesh` when there is none), centred at `at`, `size`
// across, its +y along `dir`.
void pose_flat(int& id, const char* mesh, const float at[3], const float dir[2], float size, const float tint[4]) {
    const float mat[16] = {dir[1] * size, -dir[0] * size, 0.0f, 0.0f, dir[0] * size, dir[1] * size, 0.0f, 0.0f,
                           0.0f,          0.0f,           1.0f, 0.0f, at[0],         at[1],         at[2], 1.0f};
    if (id < 0 || !mod().prop_pose(id, mat, tint, OPENRAC_PROP_ALPHA)) {
        id = mod().prop_create(mesh);
        if (id < 0 || !mod().prop_pose(id, mat, tint, OPENRAC_PROP_ALPHA)) return;
    }
    mod().prop_hide(id, false);
}

void hide_guide() {
    g_guide_alpha = 0.0f;
    if (g_guide_prop >= 0) mod().prop_hide(g_guide_prop, true);
    if (g_guide_dot >= 0) mod().prop_hide(g_guide_dot, true);
}

// The guide while a spin runs in the air, faded in and out.
void show_guide(const openrac_pose& pose) {
    using jak::StateId;
    const jak::Target& t = *g_ride.t;
    const StateId st = g_ride.rt->state;
    const bool air = !(t.control.status & jak::cstat::on_surface) && !grounded(st);
    // Only a spin (R1 with the stick to a side) turns the board away from where it goes; flips
    // (stick forward or back) and grabs keep it pointing ahead.
    const bool trick = g_ride.spin_hold > 0.05f;
    const float want = air && trick ? 1.0f : 0.0f;
    const float rate = want > g_guide_alpha ? 8.0f : 5.0f;
    g_guide_alpha += std::clamp(want - g_guide_alpha, -rate * frame_seconds(), rate * frame_seconds());
    if (g_guide_alpha <= 0.01f) {
        hide_guide();
        return;
    }
    const float at[3] = {pose.position[0], pose.position[1], pose.position[2] + 0.05f};
    const float ring_tint[4] = {1.0f, 1.0f, 1.0f, 0.4f * g_guide_alpha};
    pose_flat(g_guide_prop, "assets/fx/compass.glb", at, g_board_nose, 2.2f, ring_tint);
    // The way he travels: a soft dot on the ring.
    const float vx = pose.velocity[0], vy = pose.velocity[1], v = std::sqrt(vx * vx + vy * vy);
    if (v < 0.5f) {
        if (g_guide_dot >= 0) mod().prop_hide(g_guide_dot, true);
        return;
    }
    const float dir[2] = {vx / v, vy / v};
    const float dot_at[3] = {at[0] + dir[0] * 0.86f, at[1] + dir[1] * 0.86f, at[2]};
    const float dot_tint[4] = {1.0f, 0.85f, 0.4f, 0.55f * g_guide_alpha};
    pose_flat(g_guide_dot, "assets/fx/glow.glb", dot_at, dir, 0.45f, dot_tint);
}

} // namespace

bool riding() { return g_ride.t != nullptr; }

void pose_out_tick() {
    if (g_pose_out <= 0.0f) return;
    g_pose_out -= frame_seconds();
    if (g_pose_out <= 0.0f) {
        g_pose_out = 0.0f;
        g_last_offsets.clear();
        mod().hero_set_joints({});
        return;
    }
    mod().hero_set_joints(scaled(g_last_offsets, g_pose_out / kPoseOut));
}

bool ride_level_changed() { return riding() && mod().play_status().loads != g_ride.loads; }

void note_on_foot() {
    openrac_pose pose{};
    if (!mod().hero_pose(pose)) return;
    if (ctx().rac2 ? gc::on_foot(read_gc_hero(pose)) : hero_on_ground(pose.state)) g_ground_time = ctx().clock;
}

namespace {

// The after-image trail of a Thruster long jump (copies of him that follow him) ends, as every
// state change of the game ends it. Only his own update moves and fades the copies, so on the
// board they stood still in the air.
void end_trail() {
    const HeroLayout& h = hero_layout(ctx().rac2);
    const openrac::Memory mem = mod().memory();
    if (mem.read<int32_t>(hero_field(h.trail + h.trail_on)) == 0) return;
    const int32_t count = std::clamp(mem.read<int32_t>(hero_field(h.trail + h.trail_count)), 0, 4);
    for (int32_t i = 0; i < count; ++i) {
        const openrac::gaddr copy = hero_field(h.trail + h.trail_copies + 4u * static_cast<uint32_t>(i));
        const uint32_t moby = mem.read<uint32_t>(copy);
        if (moby == 0) continue;
        const int slot = mod().moby_slot_of(moby);
        if (slot >= 0) mod().moby_kill(slot);
        mem.write<uint32_t>(copy, 0);
    }
    mem.write<int32_t>(hero_field(h.trail + h.trail_on), 0);
    trace("trail ended");
}

// Holds him in the plain state for where the board is (gc::plain_state: standing on the ground,
// falling in the air), as the game's state change does it: the old state kept as the last, its
// timer from 0, the trail gone. What he did as he got on (a jump, a Thruster or Heli-Pack move, a
// swing) ends, so getting off never plays the rest of it.
// Going Commando: a glide under way ends as its state entry ends one: the pack's flags off and its
// fold asked for.
void hold_plain_state(bool in_air) {
    const HeroLayout& h = hero_layout(ctx().rac2);
    const openrac::Memory mem = mod().memory();
    const gc::Plain p = gc::plain_state(in_air);
    const int32_t old = mem.read<int32_t>(hero_field(h.state));
    if (old != p.state) {
        trace("hero state " + std::to_string(old) + " held as " + std::to_string(p.state));
        mem.write<int32_t>(hero_field(h.prev_state), mem.read<int32_t>(hero_field(h.last_state)));
        mem.write<int32_t>(hero_field(h.prev_mode), mem.read<int32_t>(hero_field(h.last_mode)));
        mem.write<int32_t>(hero_field(h.last_timer), mem.read<int32_t>(hero_field(h.state_timer)));
        mem.write<int32_t>(hero_field(h.last_state), old);
        mem.write<int32_t>(hero_field(h.last_mode), mem.read<int32_t>(hero_field(h.state + 8)));
        mem.write<int32_t>(hero_field(h.state), p.state);
        mem.write<int32_t>(hero_field(h.state + 4), 0);
        mem.write<int32_t>(hero_field(h.state + 8), p.mode);
        mem.write<int32_t>(hero_field(h.state_timer), 0);
    }
    end_trail();
    if (ctx().rac2 && mem.read<uint8_t>(gc_hero(gc::field::gliding)) != 0) {
        trace("glide ended");
        mem.write<uint8_t>(gc_hero(gc::field::gliding), 0);
        mem.write<uint8_t>(gc_hero(gc::field::pack_spin), 0);
        mem.write<uint16_t>(gc_hero(gc::field::hover), 0);
        mem.write<uint32_t>(gc_hero(gc::field::glide_over), 1);
    }
    interaction().hero_state = p.state;
    g_ride.start_seq = p.seq;
    g_ride.start_speed = 1.0f;
}

// Going Commando: his update's history step does not run while the board moves him, and the
// enemies aim at what it leaves (his body and aim points, his last places): they shot at where he
// got on. Kept up each frame from where the board put him.
void keep_aim_and_history(bool on_ground) {
    using namespace gc::field;
    const openrac::Memory mem = mod().memory();
    float pos[3], up[3];
    for (int k = 0; k < 3; ++k) {
        pos[k] = mem.read<float>(gc_hero(position + 4 * k));
        up[k] = -mem.read<float>(gc_hero(down_vector + 4 * k));
    }
    const gc::Aim a = gc::aim_points(pos, up, on_ground);
    for (int k = 0; k < 3; ++k) {
        mem.write<float>(gc_hero(body_point + 4 * k), a.body[k]);
        mem.write<float>(gc_hero(aim_point + 4 * k), a.aim[k]);
        if (on_ground) mem.write<float>(gc_hero(ground_point + 4 * k), pos[k]);
    }
    const gc::Ring h = gc::ring_step(mem.read<int32_t>(gc_hero(heading_index)),
                                       mem.read<int32_t>(gc_hero(heading_count)));
    const int32_t hi = (h.index + 31) % 32; // the slot written now
    mem.write<float>(gc_hero(heading_history + 4 * hi), mem.read<float>(gc_hero(heading)));
    mem.write<int32_t>(gc_hero(heading_index), h.index);
    mem.write<int32_t>(gc_hero(heading_count), h.count);
    const gc::Ring p = gc::ring_step(mem.read<int32_t>(gc_hero(place_index)),
                                       mem.read<int32_t>(gc_hero(place_count)));
    const int32_t pi = (p.index + 31) % 32;
    for (int k = 0; k < 4; ++k) {
        mem.write<float>(gc_hero(place_history + 16 * pi + 4 * k), mem.read<float>(gc_hero(position + 4 * k)));
    }
    mem.write<int32_t>(gc_hero(place_index), p.index);
    mem.write<int32_t>(gc_hero(place_count), p.count);
}

} // namespace

bool try_start_ride() {
    openrac_pose pose{};
    if (!playing() || !board_unlocked() || !mod().hero_pose(pose)) return false;
    auto t = std::make_unique<jak::Target>();
    auto rt = std::make_unique<jak::BoardRuntime>();
    t->world = &g_world;
    t->effects = &effects();
    t->display_time_factor = ctx().pal ? 6.0f : 5.0f;
    t->clock.frame_counter = ctx().clock;
    jak::movement_init(*t, to_jak_point(pose.position));
    jak::target_collide_init(*t);
    t->control.local_normal = jak::Vec{0.0f, 1.0f, 0.0f, 1.0f};
    t->control.gspot_normal = jak::Vec{0.0f, 1.0f, 0.0f, 1.0f};
    jak::update_rates(*t, 1.0f);
    Interaction& io = interaction();
    io.target = t.get();
    io.hero_state = pose.state;
    io.left = false;
    jak::attach(*t, *rt, io);

    // want-to-board?, with what Ratchet is doing as Jak's focus and the board-info kept between rides.
    // Going Commando's states are its own: only the free moves on foot get on.
    if (ctx().rac2) {
        if (!gc::can_mount(read_gc_hero(pose))) t->focus_status |= jak::focus::grabbed;
    } else {
        t->focus_status |= hero_focus(pose.state);
    }
    t->control.list_time_on_ground = g_ground_time;
    t->board->board_time = g_board_time;
    rt->board_setup = g_rode;
    feed_pad(*t, true);
    const bool ok = jak::want_to_board_p(*t);
    rt->board_setup = false; // target-board-setup's own first time, as each ride makes a new target
    if (!ok) {
        trace("no board in hero state " + std::to_string(pose.state));
        io.target = nullptr;
        return false;
    }
    t->focus_status &= ~(jak::focus::hit | jak::focus::edge_grab | jak::focus::grabbed | jak::focus::dead);

    jak::Quat q;
    jak::forward_up_nopitch_to_quaternion(q, yaw_to_jak_forward(pose.rotation[2]), jak::Vec{0, 1, 0, 0});
    t->control.quat = q;
    jak::set_quaternion(*t, q);
    jak::rot_to_dir_targ(*t);
    const jak::Vec v = to_jak_dir(pose.velocity);
    t->control.transv = jak::Vec{v.x * kUnit, v.y * kUnit, v.z * kUnit, 0.0f};
    // Jak walks onto the board with his ground already found; get-on's hop is timed from it.
    jak::CollideQuery cq;
    if (jak::find_ground(*t, cq, jak::root_prim_collide_with(*t) & ~jak::cspec::water, 8192.0f, 81920.0f, 1024.0f)) {
        t->control.gspot_pat_surfce = cq.best_pat;
    }

    find_hand(pose.position);
    g_ride.held_item = pose.item;
    g_ride.hand_search = 0;
    if (settings().trace && mod().has_world()) {
        for (const openrac_moby& m : mod().moby_list()) {
            if (!(m.flags & OPENRAC_MOBY_CREATURE)) continue;
            trace("creature " + std::to_string(m.slot) + " class " + std::to_string(m.oclass) + " at " +
                  std::to_string(m.position[0]) + "," + std::to_string(m.position[1]) + "," +
                  std::to_string(m.position[2]));
        }
    }
    trace("fall height " + std::to_string(fall_death_height()));
    trace_rails();
    g_ride.t = std::move(t);
    g_ride.rt = std::move(rt);
    g_ride.loads = mod().play_status().loads;
    g_ride.traced = jak::StateId::none;
    // What he did as he got on (a Long Jump, a glide, a swing, an attack) ends at once.
    hold_plain_state((pose.flags & OPENRAC_POSE_AIRBORNE) != 0);
    // Back on while the last ride's pose eases out: on from as far as it is.
    g_ride.pose_in = g_pose_out / kPoseOut;
    g_pose_out = 0.0f;
    g_rode = true;
    jak::go(*g_ride.t, jak::StateId::target_board_start);
    if (settings().board_camera) camera_start(*g_ride.t);
    return true;
}

// Whether the game took Ratchet over while he rode: a scene, a vendor, a death or a move from its
// own code changes his state or puts him somewhere else. The board then lets him go.
bool game_took_over() {
    openrac_pose pose{};
    if (!mod().hero_pose(pose)) return true;
    // A scene or a load: the game moves him now.
    if (mod().play_status().phase != OPENRAC_PLAY_PLAYING) {
        trace("game phase " + std::to_string(mod().play_status().phase) + ": off the board");
        return true;
    }
    // No health left (a hit from outside the board, a mod): the game's own death takes over.
    if (pose.health <= 0) {
        trace("no health: off the board");
        return true;
    }
    if (pose.state != interaction().hero_state) {
        trace("hero state " + std::to_string(pose.state) + " from the game: off the board");
        return true;
    }
    if (g_ride.has_shown) {
        const float dx = pose.position[0] - g_ride.shown[0], dy = pose.position[1] - g_ride.shown[1],
                    dz = pose.position[2] - g_ride.shown[2];
        if (dx * dx + dy * dy + dz * dz > 1.0f) {
            trace("moved by the game: off the board");
            return true;
        }
    }
    return false;
}

RideStep tick_ride(bool toggle) {
    if (game_took_over()) return RideStep::taken;
    jak::Target& t = *g_ride.t;
    advance_clock(t);
    float hero[3];
    to_game_point(t.control.trans, hero);
    jak::Vec fwd;
    jak::vector_z_quaternion(fwd, t.control.quat);
    t.camera_local_to_world = camera_matrix(hero, jak_forward_to_yaw(fwd));
    feed_pad(t, toggle);

    // A hit the board takes: its hit state takes the damage off his health (pickup_health).
    poll_hits();
    deliver_hit(t);
    if (mod().has_world()) {
        touch_creatures(t);
        break_crates(t);
    }
    carry(t);
    jak::board_tick(t);
    manual().update(t, grab_held(), balance_stick(), frame_seconds());
    effects().manual_meter(manual().active(), manual().balance());
    effects().manual_scrape(manual().active() && (t.control.status & jak::cstat::on_surface));
    float feet[3];
    to_game_point(t.control.trans, feet);
    const Ground ground = ground_under(feet);
    note_ground(t, ground);

    if (g_ride.rt->state != g_ride.traced) {
        g_ride.traced = g_ride.rt->state;
        trace(std::string("state ") + jak::state_name(g_ride.traced) + " height " +
              std::to_string(t.control.trans.y / kUnit));
    }
    if (feet[2] < fall_death_height() && !(t.control.status & jak::cstat::on_surface)) {
        // Fallen out of the level: the game's own fall to death takes over.
        trace("below the fall height: off the board");
        return RideStep::left;
    }
    if (ground.found && game_hazard(ground.surface) && (t.control.status & jak::cstat::on_surface)) {
        // Water, a death floor or a sinking liquid: the game's own rules take over, as on foot.
        trace("ground hazard " + std::to_string(ground.surface) + ": off the board");
        return RideStep::left;
    }
    if (interaction().left) return RideStep::left;
    camera_tick(t);
    return RideStep::riding;
}

void show_ride(bool last) {
    const jak::Target& t = *g_ride.t;
    openrac_pose pose{};
    if (mod().hero_pose(pose)) hold_hand(pose.item);
    jak::Vec fwd;
    jak::vector_z_quaternion(fwd, t.control.quat);
    const float yaw = jak_forward_to_yaw(fwd);
    effects().yaw = yaw;
    show_ratchet(pose, yaw, last);
    show_board(pose, yaw);
    if (last) {
        hide_guide();
    } else {
        show_guide(pose);
    }
    // An item the game still gives his hand while he rides is put away too: its pieces found again.
    // Its moby can come a few frames after the switch, so it is looked for over a quarter second.
    if (pose.item != g_ride.held_item) {
        g_ride.held_item = pose.item;
        g_ride.hand_search = 15;
    }
    if (g_ride.hand_search > 0) {
        --g_ride.hand_search;
        find_hand(pose.position, true);
    }
    hide_hand(true);
}

void end_ride() {
    if (!riding()) return;
    camera_stop(false);
    g_board_time = g_ride.t->board->board_time;
    // The riding pose eases out over the game's animation (pose_out_tick).
    g_pose_out = g_last_offsets.empty() ? 0.0f : kPoseOut;
    if (g_pose_out <= 0.0f) mod().hero_set_joints({});
    release_hand();
    release_hold();
    g_ride.look.reset();
    g_ride.spin_hold = g_ride.spin_lead = g_ride.last_spin = 0.0f;
    g_ride.spin_carry = g_ride.spin_carry_v = g_ride.drawn_turn = g_ride.drawn_rate = 0.0f;
    g_ride.spinning = false;
    g_ride.has_yaw = false;
    g_ride.has_shown = false;
    effects().stop_sounds();
    forget_ground();
    if (g_board_prop >= 0) mod().prop_hide(g_board_prop, true);
    hide_guide();
    // A combo still running ends with the ride: its line fades as after a landing.
    manual().finish(*g_ride.t);
    effects().manual_meter(false, 0.0f);
    effects().ride_over();
    interaction().target = nullptr;
    interaction().left = false;
    g_ride.t.reset();
    g_ride.rt.reset();
}

} // namespace rac1
