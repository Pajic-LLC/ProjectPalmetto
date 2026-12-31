#include <palmetto/signature_emote.hpp>
#include <palmetto/vehicle_drivetrain_hud.hpp>
#include <palmetto/context_controls.hpp>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace palmetto;
#define CHECK(x) do { if(!(x))throw std::runtime_error(std::string(__func__)+":"+std::to_string(__LINE__)+" " #x); } while(false)

static CharacterObservation settled_ground() {
    CharacterObservation s{};
    s.available = true;
    s.support = Support::walkable;
    return s;
}

static void test_hold_a_jog_and_tap_a_sprint() {
    PadRouter pad(true);
    PadSample p{};
    p.connected = true;
    CHECK(!pad.step(p, true, false, true).pad_ready);
    p.move = {0.0F, 1.0F};
    auto walk = pad.step(p, true, false, true);
    CHECK(walk.pad_ready && walk.actions.movement.explicit_pace && !walk.actions.movement.jog && !walk.actions.movement.sprint);
    p.a = true;
    auto jog = pad.step(p, true, false, true);
    CHECK(jog.actions.movement.jog && !jog.actions.movement.sprint);
    p.a = false;
    (void)pad.step(p, true, false, true);
    p.a = true;
    auto sprint = pad.step(p, true, false, true);
    CHECK(sprint.actions.movement.sprint && !sprint.actions.movement.jog);

    CHECK(std::abs(shared_walk::walk_speed(1.0F, false, false, false) - 1.28F) < 0.001F);
    CHECK(std::abs(shared_walk::walk_speed(1.0F, false, false, true) - 2.43F) < 0.001F);
    CHECK(std::abs(shared_walk::walk_speed(1.0F, false, true, false) - 4.10F) < 0.001F);
}

static void test_skuba_emote_and_slow_frame_chord() {
    static constexpr std::array<NamedClip, 4> catalog{{
        {"Signature_Emote_Tap", 21U, 0.5},
        {"Signature_Emote_Enter", 22U, 0.2},
        {"Signature_Emote_Loop", 23U, 196.0/120.0},
        {"Signature_Emote_Recover", 24U, 0.25},
    }};
    SignatureEmoteAdmission admit{};
    admit.enabled = true;
    SignatureEmotePort port;
    port.configure(catalog, admit);
    CHECK(port.available());

    const auto obs = settled_ground();
    ContextActions actions{};
    actions.movement.focused = true;
    ContextIntent ctx{};
    // rig41 eligibility requires the ordinary on-foot idle intent.
    ctx.hint = ContextHint::on_foot;
    ctx.movement.owner = ControlOwner::character;
    ctx.movement.anchor = CameraAnchor::character;
    ctx.movement.send_character = true;
    ctx.movement.cue = MotionCue::idle;

    port.step_keyboard(true, false, obs, actions, ctx);
    CHECK(port.phase() == SignatureEmotePort::Phase::pending);
    port.step_keyboard(false, false, obs, actions, ctx);
    CHECK(port.phase() == SignatureEmotePort::Phase::tap);

    port.cancel_input();
    for (unsigned i = 0; i < 20; ++i) port.step_keyboard(true, false, obs, actions, ctx);
    CHECK(port.phase() == SignatureEmotePort::Phase::enter);

#if PALMETTO_HAS_STICK_CHORD
    port.cancel_input();
    sdk::GamepadSnapshot snap{};
    snap.size = sizeof(snap);
    snap.connected = 1;
    snap.focused = 1;
    snap.armed = 1;
    snap.sequence = 1;
    std::uint64_t ts = 1'000'000;
    port.step(snap, ts, true, false, obs, actions, ctx);
    CHECK(port.phase() == SignatureEmotePort::Phase::idle);
    snap.sequence = 2; ts += 8'333;
    snap.buttons = sdk::left_stick_click;
    snap.pressed = sdk::left_stick_click;
    port.step(snap, ts, true, false, obs, actions, ctx);
    snap.sequence = 3; ts += 147'000;
    snap.buttons = sdk::stick_click_mask;
    snap.pressed = sdk::right_stick_click;
    port.step(snap, ts, true, false, obs, actions, ctx);
    CHECK(port.phase() == SignatureEmotePort::Phase::pending);
#endif
}

static void test_drivetrain_launch_control_and_hud() {
#if PALMETTO_HAS_MOTOR_DRIVETRAIN
    VehicleDrivetrainHud dt;
    CHECK(dt.configure());
    sdk::VehicleSnapshot v{};
    v.size = sizeof(v);
    v.forward_speed = 0.0F;
    for (auto& w : v.wheels) w.grounded = 1;

    vehicles::LinkedDrive last{};
    for (int i = 0; i < 60; ++i) {
        last = dt.step(v, 1.0F, 0.0F, true, 1.0F, 1.0F, false, true, 1.0 / 120.0);
        CHECK(last.valid && last.neutral_rev);
    }
    CHECK(last.rpm > 2700.0F);
    auto launch = dt.step(v, 1.0F, 0.0F, false, 1.0F, 0.0F, false, true, 1.0 / 120.0);
    CHECK(launch.valid && launch.launch_active && launch.estimated_gear >= 1);
#endif
}

int main() {
    test_hold_a_jog_and_tap_a_sprint();
    test_skuba_emote_and_slow_frame_chord();
    test_drivetrain_launch_control_and_hud();
    std::cout << "latest gameplay tests passed\n";
    return 0;
}
