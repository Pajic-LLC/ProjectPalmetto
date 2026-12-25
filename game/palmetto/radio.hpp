#pragma once

#include <vice/runtime/module_api.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace palmetto::radio {

namespace sdk = vice::runtime::module;
using StationId = std::size_t;
using Selection = std::optional<StationId>;  // nullopt is Off.

// The caller supplies an authorized, game-owned catalog. No media is opened here.
struct Cue {
    sdk::EntityId entity{};
    std::string title;
    std::string creator;
};

struct Station {
    sdk::EntityId output{};
    std::string label;
    std::vector<Cue> cues;
    std::uint64_t initial_phase_frames = 0;
};

enum class State { fresh, ready, faulted, closed };
// A single receiver route controls the already bound listener-relative
// program bank. Personal and cabin are never two independent emitters.
enum class ReceiverRoute : std::uint8_t { none,cabin,personal };
enum class Result { ok, invalid_catalog, unsupported_host, scene_not_owned,
                    not_ready, invalid_selection, invalid_volume, unavailable,
                    host_failure, invalid_receiver_route };

struct NowPlaying {
    StationId station = 0;
    std::string_view station_label;
    std::string_view title;
    std::string_view creator;
    sdk::AudioProgramSnapshot program{};
    bool tuned = false;
    float requested_gain = 0;
    std::uint32_t sample_rate = 48000;
};

class Controller {
public:
    // VICE's public presentation interface currently allows 128 program cues.
    static constexpr std::size_t max_cues_per_station = 128;
    static constexpr std::size_t max_stations = 16;  // Game UI limit.

    // Configuration owns its metadata. Construction/allocations happen before
    // callbacks; the host never retains the caller's cue array.
    explicit Controller(std::vector<Station> stations)
        : stations_(std::move(stations)) {}

    Controller(const Controller&) = delete;
    Controller& operator=(const Controller&) = delete;
    Controller(Controller&&) = delete;
    Controller& operator=(Controller&&) = delete;

    [[nodiscard]] State state() const noexcept { return state_; }
    [[nodiscard]] Selection tuned() const noexcept { return tuned_; }
    [[nodiscard]] bool cabin_active() const noexcept { return route_==ReceiverRoute::cabin; }
    [[nodiscard]] ReceiverRoute receiver_route() const noexcept {return route_;}
    [[nodiscard]] bool accepts_host(const sdk::HostApi* host) const noexcept {
        return state_==State::ready&&same_host(host);
    }
    [[nodiscard]] float volume() const noexcept { return volume_; }
    [[nodiscard]] bool selector_open() const noexcept { return selector_open_; }
    [[nodiscard]] Selection hovered() const noexcept { return hovered_; }
    [[nodiscard]] std::size_t station_count() const noexcept { return stations_.size(); }
    [[nodiscard]] std::string_view station_label(StationId station) const noexcept {
        return station<stations_.size()?std::string_view(stations_[station].label):std::string_view{};
    }

    // Only start on explicitly dedicated, muted, stopped, unbound emitters in a fresh
    // authorized scene. A program snapshot cannot prove existing cue identity,
    // so another receiver's already-bound outputs are never adopted/rebound.
    [[nodiscard]] Result start(const sdk::HostApi* host) noexcept {
        if (state_ != State::fresh) return Result::not_ready;
        if (!valid_catalog()) return Result::invalid_catalog;
        if (!supports(host)) return Result::unsupported_host;
        sdk::Context context(host);

        for (const auto& station : stations_) {
            sdk::AudioSnapshot audio{};
            sdk::AudioProgramSnapshot existing{};
            if (context.read_audio(station.output, audio) != sdk::Result::success ||
                audio.size < sizeof(audio) || !std::isfinite(audio.gain))
                return Result::unavailable;
            // VICE restores emitter time if it is already playing, even at
            // zero gain. The requested initial phase is only authoritative on
            // a stopped output. Never inherit an old receiver's clock.
            if (audio.gain != 0 || audio.playing != 0)
                return Result::scene_not_owned;
            auto bound = context.read_audio_program(station.output, existing);
            if (bound == sdk::Result::success) return Result::scene_not_owned;
            if (bound != sdk::Result::not_found) return Result::unavailable;
            for (const auto& cue : station.cues) {
                // The station's own output may also be its first cue. Other
                // cue entities are read-only sources and must already be silent.
                if (same(cue.entity, station.output)) continue;
                audio = {};
                if (context.read_audio(cue.entity, audio) != sdk::Result::success ||
                    audio.size < sizeof(audio) || !std::isfinite(audio.gain))
                    return Result::unavailable;
                if (audio.playing != 0 && audio.gain != 0)
                    return Result::scene_not_owned;
                existing = {};
                bound = context.read_audio_program(cue.entity, existing);
                if (bound == sdk::Result::success) return Result::scene_not_owned;
                if (bound != sdk::Result::not_found) return Result::unavailable;
            }
        }

        host_context_ = host->context;
        // Bind each program once, at zero gain on its dedicated output.
        // All subsequent tuning changes use gain, never transport or rebinding.
        for (StationId i = 0; i < stations_.size(); ++i) {
            const auto& station = stations_[i];
            std::array<sdk::EntityId, max_cues_per_station> cues{};
            for (std::size_t j = 0; j < station.cues.size(); ++j)
                cues[j] = station.cues[j].entity;
            if (context.bind_audio_program(station.output, cues.data(),
                    static_cast<std::uint32_t>(station.cues.size()),
                    station.initial_phase_frames) != sdk::Result::success)
                return fault(host);
            owned_[i] = true;
            if (context.set_audio_program_listener_relative(station.output, true) !=
                    sdk::Result::success)
                return fault(host);
            sdk::AudioProgramSnapshot snapshot{};
            sdk::AudioSnapshot audio{};
            if (!read_program(context, i, snapshot) ||
                context.read_audio(station.output, audio) != sdk::Result::success ||
                audio.size < sizeof(audio) || audio.playing != 1 || audio.gain != 0 ||
                audio.pitch != 1)
                return fault(host);
        }
        state_ = State::ready;
        return Result::ok;
    }

    [[nodiscard]] Result tune(const sdk::HostApi* host, Selection selection) noexcept {
        return change(host, selection, route_, volume_);
    }

    // Progress through the configured stations and Off, without resetting any
    // live broadcast. Availability is all-or-nothing at start.
    [[nodiscard]] Result next(const sdk::HostApi* host) noexcept {
        if (state_ != State::ready) return Result::not_ready;
        Selection next_station = tuned_ && *tuned_ + 1 == stations_.size()
                                      ? Selection{} : Selection{tuned_ ? *tuned_ + 1 : 0};
        return tune(host, next_station);
    }

    // Game-owned cabin state only: exiting mutes the receiver, not the station
    // clock or the selection. Re-entering resumes the same live program.
    [[nodiscard]] Result set_cabin_active(const sdk::HostApi* host, bool active) noexcept {
        return set_receiver_route(host,active?ReceiverRoute::cabin:ReceiverRoute::none);
    }
    [[nodiscard]] Result set_receiver_route(const sdk::HostApi* host, ReceiverRoute route) noexcept {
        return change(host,tuned_,route,volume_);
    }
    // Select station plus route atomically (never unmute a prior station for
    // one callback just before a personal selection commits).
    [[nodiscard]] Result select_receiver(const sdk::HostApi* host,Selection selection,ReceiverRoute route) noexcept {
        return change(host,selection,route,volume_);
    }
    [[nodiscard]] Result set_volume(const sdk::HostApi* host, float volume) noexcept {
        return change(host, tuned_, route_, volume);
    }

    // Selector/UI state is independent of tuning. Hover and cancel are pure
    // game state changes; current/preview read a fresh authoritative snapshot.
    [[nodiscard]] bool open_selector() noexcept {
        if (state_ != State::ready) return false;
        selector_open_ = true;
        hovered_ = tuned_;
        return true;
    }

    [[nodiscard]] bool hover(Selection selection) noexcept {
        if (!selector_open_ || state_ != State::ready || !valid_selection(selection))
            return false;
        hovered_ = selection;
        return true;
    }

    void cancel_selector() noexcept {
        selector_open_ = false;
        hovered_.reset();
    }

    [[nodiscard]] Result commit_selector(const sdk::HostApi* host) noexcept {
        return commit_selector(host,route_);
    }
    [[nodiscard]] Result commit_selector(const sdk::HostApi* host,ReceiverRoute route) noexcept {
        if (!selector_open_ || state_ != State::ready) return Result::not_ready;
        const auto result = select_receiver(host,hovered_,route);
        if (result == Result::ok) cancel_selector();
        return result;
    }

    [[nodiscard]] std::optional<NowPlaying> current(const sdk::HostApi* host) const noexcept {
        return tuned_ ? observe(host, *tuned_) : std::nullopt;
    }

    [[nodiscard]] std::optional<NowPlaying> preview(const sdk::HostApi* host) const noexcept {
        return selector_open_ && hovered_ ? observe(host, *hovered_) : std::nullopt;
    }

    [[nodiscard]] std::optional<NowPlaying> observe(
        const sdk::HostApi* host, StationId station) const noexcept {
        if (state_ != State::ready || station >= stations_.size() || !same_host(host))
            return std::nullopt;
        const auto& spec = stations_[station];
        sdk::Context context(host);
        sdk::AudioProgramSnapshot snapshot{};
        if (!read_program(context, station, snapshot)) return std::nullopt;
        const auto& cue = spec.cues[snapshot.cue_index];
        return NowPlaying{station, spec.label, cue.title, cue.creator, snapshot,
            tuned_ && *tuned_ == station,
            audible(tuned_, route_, volume_) == Selection{station} ? volume_ : 0.0F};
    }

    // The SDK exposes no unbind; silence only owned programs. Invoke in the
    // same writable scene before teardown. A failed mute is reported, not
    // described as guaranteed silence. Rebuilding requires a fresh scene.
    [[nodiscard]] Result close(const sdk::HostApi* host) noexcept {
        if (state_ != State::ready && state_ != State::faulted) return Result::not_ready;
        if (!same_host(host)) return Result::unsupported_host;
        const bool silenced = mute_owned(host);
        state_ = silenced ? State::closed : State::faulted;
        tuned_.reset();
        route_ = ReceiverRoute::none;
        cancel_selector();
        return silenced ? Result::ok : Result::host_failure;
    }

private:
    static bool same(sdk::EntityId a, sdk::EntityId b) noexcept {
        return std::equal(std::begin(a.bytes), std::end(a.bytes), std::begin(b.bytes));
    }
    static bool nonnil(sdk::EntityId id) noexcept {
        return std::any_of(std::begin(id.bytes), std::end(id.bytes),
                           [](auto byte) { return byte != 0; });
    }
    static bool supports(const sdk::HostApi* host) noexcept {
        // One extent check covers the earlier audio/program slots. Context's
        // own append-only ABI checks remain in use for all actual calls.
        return host && host->abi_version == sdk::abi_version &&
               host->size >= offsetof(sdk::HostApi, set_audio_program_listener_relative) +
                             sizeof(host->set_audio_program_listener_relative) &&
               host->context && host->read_audio && host->control_audio &&
               host->bind_audio_program && host->read_audio_program &&
               host->set_audio_program_listener_relative;
    }
    bool same_host(const sdk::HostApi* host) const noexcept {
        return supports(host) && host->context == host_context_;
    }
    bool valid_selection(Selection selected) const noexcept {
        return !selected || *selected < stations_.size();
    }
    bool valid_catalog() const noexcept {
        if (stations_.empty() || stations_.size() > max_stations) return false;
        for (StationId i = 0; i < stations_.size(); ++i) {
            const auto& station = stations_[i];
            if (!nonnil(station.output) || station.label.empty() ||
                station.cues.empty() || station.cues.size() > max_cues_per_station)
                return false;
            for (StationId j = 0; j < stations_.size(); ++j) {
                if (i != j && same(station.output, stations_[j].output)) return false;
                for (const auto& cue : station.cues) {
                    if (!nonnil(cue.entity) ||
                        (i != j && same(cue.entity, stations_[j].output)))
                        return false;
                }
            }
        }
        return true;
    }
    bool read_program(sdk::Context& ctx, StationId i,
                      sdk::AudioProgramSnapshot& snapshot) const noexcept {
        if (ctx.read_audio_program(stations_[i].output, snapshot) != sdk::Result::success)
            return false;
        return snapshot.size >= sizeof(snapshot) &&
               snapshot.cue_count == stations_[i].cues.size() &&
               snapshot.cue_index < snapshot.cue_count && snapshot.cycle_frames > 0 &&
               snapshot.program_frame < snapshot.cycle_frames &&
               snapshot.cue_frame <= snapshot.program_frame;
    }
    static bool valid_route(ReceiverRoute route) noexcept {
        return route==ReceiverRoute::none||route==ReceiverRoute::cabin||route==ReceiverRoute::personal;
    }
    static Selection audible(Selection selection, ReceiverRoute route, float gain) noexcept {
        return route!=ReceiverRoute::none&&gain>0 ? selection : std::nullopt;
    }
    bool gain(sdk::Context& ctx, StationId station, float value) const noexcept {
        // Verify a program still exists before touching gain; never apply a
        // program command to a now-unbound plain world emitter.
        sdk::AudioProgramSnapshot snapshot{};
        if (!read_program(ctx, station, snapshot)) return false;
        // VICE continuous programs reject stop, restart and non-unity pitch.
        return ctx.control_audio(stations_[station].output, value, 1.0F, true, false) ==
               sdk::Result::success;
    }
    bool mute_owned(const sdk::HostApi* host) const noexcept {
        if (!same_host(host)) return false;
        sdk::Context ctx(host);
        bool all_ok = true;
        for (StationId i = 0; i < stations_.size(); ++i) {
            if (owned_[i] && !gain(ctx, i, 0.0F)) all_ok = false;
        }
        return all_ok;
    }
    Result fault(const sdk::HostApi* host) noexcept {
        (void)mute_owned(host);  // Best effort only, never promises silence.
        state_ = State::faulted;
        tuned_.reset();
        route_ = ReceiverRoute::none;
        cancel_selector();
        return Result::host_failure;
    }
    Result change(const sdk::HostApi* host, Selection selected, ReceiverRoute route,
                  float volume) noexcept {
        if (state_ != State::ready) return Result::not_ready;
        if (!same_host(host)) return Result::unsupported_host;
        if (!valid_selection(selected)) return Result::invalid_selection;
        if (!valid_route(route)) return Result::invalid_receiver_route;
        if (!std::isfinite(volume) || volume < 0 || volume > 1)
            return Result::invalid_volume;
        if (selected == tuned_ && route == route_ && volume == volume_)
            return Result::ok;

        sdk::Context ctx(host);
        const auto old_output = audible(tuned_, route_, volume_);
        const auto new_output = audible(selected, route, volume);
        // Validate the target program before touching any gain. Degraded
        // snapshots must not turn into stale/current track claims.
        if (selected != tuned_ || (new_output && new_output != old_output)) {
            sdk::AudioProgramSnapshot snapshot{};
            if (selected && !read_program(ctx, *selected, snapshot))
                return Result::unavailable;
        }
        // Mute before enabling a different output. On any write failure,
        // never activate a second receiver or continue claiming a valid tune.
        if (old_output && old_output != new_output && !gain(ctx, *old_output, 0.0F))
            return fault(host);
        if (new_output && (new_output != old_output || volume != volume_) &&
            !gain(ctx, *new_output, volume))
            return fault(host);
        tuned_ = selected;
        route_ = route;
        volume_ = volume;
        return Result::ok;
    }

    std::vector<Station> stations_;
    std::array<bool, max_stations> owned_{};
    State state_ = State::fresh;
    void* host_context_ = nullptr;
    Selection tuned_;
    Selection hovered_;
    ReceiverRoute route_=ReceiverRoute::none;
    bool selector_open_ = false;
    float volume_ = 1.0F;
};

}  // namespace palmetto::radio
