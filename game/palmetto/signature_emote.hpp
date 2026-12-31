#pragma once
#include "context_controls.hpp"
#include "rig_profile.hpp"
#include "vice_bridge.hpp"
#include <vice/runtime/module_api.hpp>
#if defined(__has_include) && __has_include(<vice/runtime/stick_chord.hpp>)
#include <vice/runtime/stick_chord.hpp>
#define PALMETTO_HAS_STICK_CHORD 1
#else
#define PALMETTO_HAS_STICK_CHORD 0
#endif
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace palmetto {
namespace sdk = vice::runtime::module;

// Public opt-in admission for the character signature emote (Skuba).
// A public or private scene enables this explicitly and supplies its own
// cooked rig catalog; no private rig digests or owner bindings live here.
struct SignatureEmoteAdmission {
    bool enabled = false;
    bool reviewed_stationary_tap = false;
    bool reviewed_held_loop = false;
    bool reviewed_endpoints = false;
    std::string_view expected_rig_sha256{};
    std::string_view actual_rig_sha256{};
};

inline bool signature_requested(const SignatureEmoteAdmission& a) noexcept {
    return a.enabled || a.reviewed_stationary_tap || a.reviewed_held_loop ||
           a.reviewed_endpoints || !a.expected_rig_sha256.empty();
}

struct SignatureClips {
    NamedClip tap{}, enter{}, loop{}, recover{};
};

inline std::optional<SignatureClips> signature_catalog(
    std::span<const NamedClip> catalog,
    const SignatureEmoteAdmission& admission) noexcept {
    if (!admission.enabled &&
        !(admission.reviewed_stationary_tap && admission.reviewed_held_loop && admission.reviewed_endpoints)) {
        return {};
    }
    if (!admission.expected_rig_sha256.empty() &&
        admission.expected_rig_sha256 != admission.actual_rig_sha256) {
        return {};
    }
    const auto find_clip = [&](std::string_view primary, std::string_view fallback) -> std::optional<NamedClip> {
        std::optional<NamedClip> found;
        for (const auto& entry : catalog) {
            if (entry.name == primary && std::isfinite(entry.duration_seconds) && entry.duration_seconds > 0.05) {
                if (found) return {};
                found = entry;
            }
        }
        if (found) return found;
        for (const auto& entry : catalog) {
            if (entry.name == fallback && std::isfinite(entry.duration_seconds) && entry.duration_seconds > 0.05) {
                if (found) return {};
                found = entry;
            }
        }
        return found;
    };
    const auto tap = find_clip("Signature_Emote_Tap_Wrist", "Signature_Emote_Tap");
    const auto enter = find_clip("Signature_Emote_Enter_Wrist", "Signature_Emote_Enter");
    const auto loop = find_clip("Signature_Emote_Loop_Wrist", "Signature_Emote_Loop");
    const auto recover = find_clip("Signature_Emote_Recover_Wrist", "Signature_Emote_Recover");
    if (!tap || !enter || !loop || !recover) return {};
    return SignatureClips{*tap, *enter, *loop, *recover};
}

class SignatureEmotePort final {
public:
    enum class Phase : std::uint8_t { idle, pending, tap, enter, loop, blend, recover };

private:
    static constexpr unsigned hold_ticks = 18;
    static constexpr unsigned blend_ticks = 12;

#if PALMETTO_HAS_STICK_CHORD
    // Cosmetic timing (160ms chord window) absorbs slow render frames (e.g. 147ms)
    // while still requiring clean press edges, both sticks held, and neutral rearm.
    sdk::StickChord chord_{sdk::StickChordTiming::cosmetic};
#endif
    std::optional<SignatureClips> clips_{};
    Phase phase_ = Phase::idle;
    unsigned elapsed_ = 0;
    bool released_enter_ = false;
    bool key_was_held_ = false;
    bool sent_clip_ = false;
    std::uint32_t active_clip_ = 0;

    void enter_phase(Phase next) noexcept {
        phase_ = next;
        elapsed_ = 0;
        if (next != Phase::enter) released_enter_ = false;
        sent_clip_ = false;
    }

    void reset_phase() noexcept {
        phase_ = Phase::idle;
        elapsed_ = 0;
        released_enter_ = false;
        sent_clip_ = false;
    }

    static bool still_eligible(const CharacterObservation& observed,
                               const ContextActions& actions,
                               const ContextIntent& context) noexcept {
        return settled(observed) &&
               !actions.focus_held && !actions.b_pressed &&
               !actions.movement.hop_pressed && !actions.movement.interact_pressed &&
               !actions.movement.tail_brace &&
               magnitude(actions.movement.move) <= 0.15F &&
               magnitude(observed.measured_velocity) <= 0.25F &&
               !context.strike.lock_motion && !context.charging;
    }

public:
    void configure(std::span<const NamedClip> catalog,
                   const SignatureEmoteAdmission& admission) noexcept {
        reset_phase();
        key_was_held_ = false;
#if PALMETTO_HAS_STICK_CHORD
        chord_.reset_input_session();
#endif
        clips_ = signature_catalog(catalog, admission);
    }

    [[nodiscard]] bool available() const noexcept { return clips_.has_value(); }
    [[nodiscard]] Phase phase() const noexcept { return phase_; }
    [[nodiscard]] bool competing() const noexcept { return phase_ != Phase::idle; }
    [[nodiscard]] bool active() const noexcept {
        return phase_ == Phase::tap || phase_ == Phase::enter ||
               phase_ == Phase::loop || phase_ == Phase::blend || phase_ == Phase::recover;
    }

    void cancel_input() noexcept {
        reset_phase();
        key_was_held_ = false;
#if PALMETTO_HAS_STICK_CHORD
        chord_.reset_input_session();
#endif
    }

#if PALMETTO_HAS_STICK_CHORD
    void step(const sdk::GamepadSnapshot& trusted, std::uint64_t timestamp,
              bool controller_ready, bool modal,
              const CharacterObservation& observed,
              const ContextActions& actions,
              const ContextIntent& context) noexcept {
        if (!available()) return;
        const bool extra_button = ((trusted.buttons | trusted.pressed | trusted.released) & ~sdk::stick_click_mask) != 0;
        const bool raw_cancel = trusted.left_trigger > 0.15F || trusted.right_trigger > 0.5F ||
                                std::hypot(trusted.left_x, trusted.left_y) > 0.15F;
        const bool ready = controller_ready && !modal && !extra_button && !raw_cancel &&
                           still_eligible(observed, actions, context);
        const auto chord = chord_.step(trusted, timestamp, !ready && competing(), ready);
        if (!ready || chord.cancelled) { reset_phase(); return; }
        if (!chord.accepted_update) return;
        advance_chord(chord.chord_started, chord.chord_held, chord.chord_released);
    }
#endif

    // Optional keyboard trigger (e.g. Key::k on foot) using the same tap/enter/loop/recover state machine.
    void step_keyboard(bool held, bool modal,
                       const CharacterObservation& observed,
                       const ContextActions& actions,
                       const ContextIntent& context) noexcept {
        if (!available()) return;
        const bool ready = !modal && still_eligible(observed, actions, context);
        const bool started = held && !key_was_held_;
        const bool released = !held && key_was_held_;
        key_was_held_ = held;
        if (!ready) { reset_phase(); return; }
        advance_chord(started, held, released);
    }

    void advance_chord(bool started, bool held, bool released) noexcept {
        switch (phase_) {
            case Phase::idle:
                if (started && held) { enter_phase(Phase::pending); elapsed_ = 1; }
                break;
            case Phase::pending:
                if (released) { enter_phase(Phase::tap); break; }
                if (!held) { reset_phase(); break; }
                if (++elapsed_ >= hold_ticks) enter_phase(Phase::enter);
                break;
            case Phase::enter:
                if (released) released_enter_ = true;
                else if (!released_enter_ && !held) { reset_phase(); break; }
                break;
            case Phase::loop:
                if (released) enter_phase(Phase::blend);
                else if (!held) reset_phase();
                break;
            case Phase::tap:
            case Phase::blend:
            case Phase::recover:
                break;
        }
    }

    [[nodiscard]] bool present(sdk::Context& c, const vice_bridge::Observation& obs) noexcept {
        if (!available() || !active() || !usable(obs.game) || obs.game.attached) return false;
        const NamedClip* target = nullptr;
        bool looping = false;
        switch (phase_) {
            case Phase::tap: target = &clips_->tap; break;
            case Phase::enter: target = &clips_->enter; break;
            case Phase::loop: target = &clips_->loop; looping = true; break;
            case Phase::blend:
                if (++elapsed_ >= blend_ticks) { enter_phase(Phase::recover); target = &clips_->recover; }
                else { target = &clips_->loop; looping = true; }
                break;
            case Phase::recover: target = &clips_->recover; break;
            case Phase::idle:
            case Phase::pending:
                return false;
        }
        if (!target) return false;
        if (!sent_clip_ || active_clip_ != target->index) {
            const auto r = c.control_animation(obs.actor, target->index, 1.0F, true, looping, true);
            if (r != sdk::Result::success) { reset_phase(); return false; }
            sent_clip_ = true;
            active_clip_ = target->index;
            elapsed_ = 0;
            return true;
        }
        ++elapsed_;
        const unsigned clip_ticks = static_cast<unsigned>(std::max(1L, std::lround(target->duration_seconds * 120.0)));
        if (!looping && elapsed_ >= clip_ticks) {
            if (phase_ == Phase::enter) {
                enter_phase(released_enter_ ? Phase::recover : Phase::loop);
            } else {
                reset_phase();
                return false;
            }
        }
        return true;
    }
};

} // namespace palmetto
