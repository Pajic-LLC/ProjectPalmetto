#pragma once

#include "context_controls.hpp"
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace palmetto::hud {

// Presentation-only data. The current VICE module ABI has no game HUD draw
// callbacks. A future compositor maps these semantics to actual input glyphs,
// verified visible screen anchors, fonts and screen-space geometry.
enum class Mode : std::uint8_t {
    hidden, on_foot, focus_empty, focus_wait, focus_ready, charge, striking, vehicle, radio
};
enum class MarkerTone : std::uint8_t { focused, charging, striking };
enum class Action : std::uint8_t {
    hop, focus, release_focus, kick, release_kick, box,
    enter_vehicle, exit_vehicle, open_radio, confirm_radio, cancel_radio,
    radio_off
};
enum class Gesture : std::uint8_t { press, hold, release, tap_or_hold };

struct Prompt {
    Action action = Action::hop;
    Gesture gesture = Gesture::press;
    friend bool operator==(const Prompt&, const Prompt&) = default;
};
struct Marker {
    // Game-local identity only. Not a projected coordinate, visible draw,
    // or resolved world entity. The renderer must confirm current projection.
    NpcId target = 0;
    MarkerTone tone = MarkerTone::focused;
};
struct Meter {
    float fraction = 0;  // Authoritative normalized context charge, not a clock.
    bool full = false;
};
struct Options {
    bool presentation_active = false; // Current focused, active presentation.
    bool bindings_available = false; // An actual input adapter can resolve glyphs.
    bool vehicle_candidate = false;  // From the current verified scene query.
    bool radio_available = false;    // Verified local controller ready.
    bool radio_selector_open = false;
    bool strike_actions_available = false; // Authoritative current focus/support/cooldown readiness.
};
struct State {
    Mode mode = Mode::hidden;
    std::optional<Marker> marker;
    std::optional<Meter> meter;
    // Two chips max for on-foot/cabin context; a radio picker may show three
    // distinct actions. No strings, text stack, world mutation or art assets.
    std::array<Prompt, 3> prompts{};
    std::size_t prompt_count = 0;
};

namespace detail {
inline bool foot(const ContextIntent& i) noexcept {
    return i.movement.owner == ControlOwner::character &&
           i.movement.anchor == CameraAnchor::character;
}
inline bool vehicle(const ContextIntent& i) noexcept {
    return i.movement.owner == ControlOwner::vehicle &&
           i.movement.anchor == CameraAnchor::carrier;
}
inline bool idle_strike(const ContextIntent& i) noexcept {
    return i.strike.kind == StrikeKind::none &&
           i.strike.phase == StrikePhase::idle && !i.strike.lock_motion &&
           !i.strike.reaction && i.strike.target == 0;
}
inline bool target(const ContextIntent& i) noexcept {
    // Do not project a planar relative vector or invent visibility. Only
    // preserve the selection from the current contextual observation.
    return i.focus.held && i.focus.target != 0 && palmetto::finite(i.focus.relative) &&
           std::isfinite(palmetto::magnitude(i.focus.relative)) &&
           palmetto::magnitude(i.focus.relative) > 0;
}
inline void hint(State& out, Options opts, Action action, Gesture gesture) noexcept {
    if (opts.bindings_available && out.prompt_count < out.prompts.size())
        out.prompts[out.prompt_count++] = {action, gesture};
}
inline bool striking(const ContextIntent& i) noexcept {
    return i.strike.lock_motion && i.strike.target == i.focus.target &&
           (i.strike.kind == StrikeKind::punch || i.strike.kind == StrikeKind::kick) &&
           (i.strike.phase == StrikePhase::windup || i.strike.phase == StrikePhase::accent ||
            i.strike.phase == StrikePhase::recovery) &&
           std::isfinite(i.strike.strength) && i.strike.strength >= 0 &&
           i.strike.strength <= 1;
}
}  // namespace detail

// Compute a fresh, bounded semantic presentation every update. No cached stale
// target/charge when focus, vehicle ownership, observation or a device is lost.
// Callers may retain only the newest result for a read-only frame callback.
[[nodiscard]] inline State derive(const ContextIntent& i, Options opts) noexcept {
    State out{};
    if (!opts.presentation_active) return out;

    using detail::hint;
    switch (i.hint) {
    case ContextHint::unavailable:
        return out;
    case ContextHint::on_foot:
        if (!detail::foot(i) || i.focus.held || i.focus.target ||
            i.charging || !detail::idle_strike(i)) return out;
        // A pending mount is not a completed attachment; do not prematurely
        // change to cabin hints or invite another entry during this tick.
        if (i.movement.mount != MountIntent::none) return out;
        out.mode = Mode::on_foot;
        hint(out, opts, Action::hop, Gesture::press);
        if (opts.vehicle_candidate)
            hint(out, opts, Action::enter_vehicle, Gesture::press);
        else
            hint(out, opts, Action::focus, Gesture::hold);
        return out;
    case ContextHint::focusing_no_target:
        if (!detail::foot(i) || !i.focus.held || i.focus.target ||
            i.charging || !detail::idle_strike(i) ||
            i.movement.mount != MountIntent::none) return out;
        out.mode = Mode::focus_empty;
        hint(out, opts, Action::release_focus, Gesture::release);
        return out;
    case ContextHint::focusing_target:
        if (!detail::foot(i) || !detail::target(i) || i.charging ||
            !detail::idle_strike(i) || i.movement.mount != MountIntent::none)
            return out;
        out.marker = Marker{i.focus.target, MarkerTone::focused};
        // A visible target does not establish grounded/cooldown readiness.
        // Only actual game controller evidence may enable attack prompts.
        if (!opts.strike_actions_available) {
            out.mode = Mode::focus_wait;
            hint(out, opts, Action::release_focus, Gesture::release);
            return out;
        }
        out.mode = Mode::focus_ready;
        hint(out, opts, Action::kick, Gesture::tap_or_hold);
        hint(out, opts, Action::box, Gesture::press);
        return out;
    case ContextHint::charging:
        if (!detail::foot(i) || !detail::target(i) || !i.charging ||
            !detail::idle_strike(i) || i.movement.mount != MountIntent::none ||
            !std::isfinite(i.charge_fraction) || i.charge_fraction < 0 ||
            i.charge_fraction > 1) return out;
        out.mode = Mode::charge;
        out.marker = Marker{i.focus.target, MarkerTone::charging};
        out.meter = Meter{i.charge_fraction, i.charge_fraction == 1};
        hint(out, opts, Action::release_kick, Gesture::release);
        hint(out, opts, Action::release_focus, Gesture::release);
        return out;
    case ContextHint::striking:
        if (!detail::foot(i) || !detail::target(i) || i.charging ||
            !detail::striking(i) || i.movement.mount != MountIntent::none)
            return out;
        out.mode = Mode::striking;
        out.marker = Marker{i.focus.target, MarkerTone::striking};
        // Avoid promising a fresh attack during a locked animation cycle.
        hint(out, opts, Action::release_focus, Gesture::release);
        return out;
    case ContextHint::vehicle:
        if (!detail::vehicle(i) || i.focus.held || i.focus.target ||
            i.charging || !detail::idle_strike(i)) return out;
        if (i.movement.mount != MountIntent::none) return out;
        if (opts.radio_available && opts.radio_selector_open) {
            out.mode = Mode::radio;
            hint(out, opts, Action::confirm_radio, Gesture::release);
            hint(out, opts, Action::cancel_radio, Gesture::press);
            hint(out, opts, Action::radio_off, Gesture::press);
        } else {
            out.mode = Mode::vehicle;
            hint(out, opts, Action::exit_vehicle, Gesture::press);
            if (opts.radio_available) hint(out, opts, Action::open_radio, Gesture::hold);
        }
        return out;
    }
    return out; // Reject unknown enum values, including future unhandled states.
}

}  // namespace palmetto::hud
