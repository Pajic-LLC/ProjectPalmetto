#include "../game/palmetto/radio.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <map>
#include <string_view>
#include <utility>
#include <vector>

namespace {
namespace radio = palmetto::radio;
namespace sdk = vice::runtime::module;
using radio::Controller;
using radio::Result;
using radio::State;

sdk::EntityId id(unsigned value) noexcept {
    sdk::EntityId result{};
    result.bytes[15] = static_cast<std::uint8_t>(value);
    return result;
}

unsigned key(sdk::EntityId value) noexcept { return value.bytes[15]; }

struct Emitter {
    std::uint64_t frames = 0;  // Synthetic timing only. No audio data.
    float gain = 0;
    bool playing = false;
};

struct Program {
    std::vector<unsigned> cues;
    std::uint64_t initial = 0;
    bool relative = false;
};

struct Write {
    unsigned emitter;
    float gain;
};

struct Host {
    sdk::HostApi api{};
    std::map<unsigned, Emitter> emitters;
    std::map<unsigned, Program> programs;
    std::vector<Write> writes;
    std::uint64_t clock = 0;
    unsigned binds = 0, relative_calls = 0, reads = 0, invalid_transport = 0;
    unsigned fail_bind = 0, fail_relative = 0, fail_control = 0;
    unsigned fail_read = 0, malformed_read = 0;

    Host() {
        for (unsigned i : {1, 2, 3, 11, 12, 13, 14}) emitters[i] = Emitter{100};
        emitters[12].frames = 50;
        emitters[13].frames = 90;
        emitters[14].frames = 110;

        api.context = this;
        api.read_audio = [](void* value, sdk::EntityId e, sdk::AudioSnapshot* out) noexcept {
            auto& h = *static_cast<Host*>(value);
            auto item = h.emitters.find(key(e));
            if (item == h.emitters.end()) return sdk::Result::not_found;
            *out = {};
            out->playing = item->second.playing ? 1U : 0U;
            out->gain = item->second.gain;
            out->pitch = 1;
            return sdk::Result::success;
        };
        api.bind_audio_program = [](void* value, sdk::EntityId e, const sdk::EntityId* refs,
                                    std::uint32_t count, std::uint64_t initial) noexcept {
            auto& h = *static_cast<Host*>(value);
            const auto output = key(e);
            ++h.binds;
            if (output == h.fail_bind || !h.emitters.contains(output) || !count ||
                h.programs.contains(output)) return sdk::Result::invalid_argument;
            Program p;
            for (std::uint32_t i = 0; i < count; ++i) {
                const unsigned cue = key(refs[i]);
                if (!h.emitters.contains(cue)) return sdk::Result::not_found;
                p.cues.push_back(cue);
            }
            p.initial = initial;
            h.programs[output] = std::move(p);
            h.emitters[output].playing = true;
            return sdk::Result::success;
        };
        api.set_audio_program_listener_relative = [](void* value, sdk::EntityId e,
                                                     std::uint32_t enabled) noexcept {
            auto& h = *static_cast<Host*>(value);
            const auto output = key(e);
            ++h.relative_calls;
            if (output == h.fail_relative || !h.programs.contains(output) || enabled != 1U)
                return sdk::Result::invalid_argument;
            h.programs[output].relative = true;
            return sdk::Result::success;
        };
        api.read_audio_program = [](void* value, sdk::EntityId e,
                                    sdk::AudioProgramSnapshot* out) noexcept {
            auto& h = *static_cast<Host*>(value);
            const unsigned output = key(e);
            ++h.reads;
            if (output == h.fail_read) return sdk::Result::unavailable;
            auto found = h.programs.find(output);
            if (found == h.programs.end()) return sdk::Result::not_found;
            auto& p = found->second;
            std::uint64_t cycle = 0;
            for (auto c : p.cues) cycle += h.emitters[c].frames;
            *out = {};
            out->cue_count = static_cast<std::uint32_t>(p.cues.size());
            out->cycle_frames = cycle;
            out->program_frame = (h.clock + p.initial) % cycle;
            std::uint64_t frame = out->program_frame;
            while (frame >= h.emitters[p.cues[out->cue_index]].frames)
                frame -= h.emitters[p.cues[out->cue_index++]].frames;
            out->cue_frame = frame;
            if (output == h.malformed_read) out->cue_index = out->cue_count;
            return sdk::Result::success;
        };
        api.control_audio = [](void* value, sdk::EntityId e, float gain, float pitch,
                               std::uint32_t playing, std::uint32_t restart) noexcept {
            auto& h = *static_cast<Host*>(value);
            unsigned output = key(e);
            h.writes.push_back({output, gain});
            if (playing != 1U || restart != 0U || pitch != 1 ||
                !h.programs.contains(output)) {
                ++h.invalid_transport;
                return sdk::Result::invalid_argument;
            }
            if (output == h.fail_control) return sdk::Result::unavailable;
            h.emitters[output].gain = gain;
            return sdk::Result::success;
        };
    }
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;

    bool muted(unsigned output) const { return emitters.at(output).gain == 0; }
    bool relative(unsigned output) const { return programs.at(output).relative; }
};

std::vector<radio::Station> catalog() {
    // Two neutral, separate programs; no real station/cue information.
    return {{id(1), "Fixture A", {{id(11), "Cue A1", "Source A"},
                                {id(12), "Cue A2", "Source B"}}, 0},
            {id(2), "Fixture B", {{id(13), "Cue B1", "Source C"},
                                {id(14), "Cue B2", "Source D"}}, 30}};
}

void expect_start(Host& h, Controller& r) {
    assert(r.start(&h.api) == Result::ok);
    assert(r.state() == State::ready);
    assert(h.binds == 2 && h.relative_calls == 2);
    assert(h.relative(1) && h.relative(2));
    assert(h.muted(1) && h.muted(2));
    assert(h.writes.empty());
    assert(!r.tuned() && !r.current(&h.api));
}

void initial_binding() {
    Host h;
    Controller r(catalog());
    expect_start(h, r);
    const auto a = r.observe(&h.api, 0);
    const auto b = r.observe(&h.api, 1);
    assert(a && a->station_label == "Fixture A" && a->title == "Cue A1");
    assert(b && b->program.program_frame == 30 && !b->tuned);
    assert(r.start(&h.api) == Result::not_ready && h.binds == 2);
}

void independent_clock_and_metadata() {
    Host h;
    Controller r(catalog());
    expect_start(h, r);
    assert(r.set_cabin_active(&h.api, true) == Result::ok);
    assert(r.tune(&h.api, 0) == Result::ok);
    assert(!h.muted(1) && h.muted(2));
    h.clock += 110;
    auto a = r.current(&h.api);
    auto b = r.observe(&h.api, 1);
    assert(a && a->title == "Cue A2" && a->program.cue_frame == 10 && a->tuned);
    assert(b && b->title == "Cue B2" && b->program.cue_frame == 50 && !b->tuned);
    assert(r.tune(&h.api, 1) == Result::ok);
    assert(h.muted(1) && !h.muted(2));
    assert(h.writes.size() == 3 && h.writes[1].emitter == 1 &&
           h.writes[1].gain == 0 && h.writes[2].emitter == 2);
    h.clock += 60;  // Both programs crossed a loop while one was muted.
    auto now_a = r.observe(&h.api, 0);
    auto now_b = r.current(&h.api);
    assert(now_a && now_a->title == "Cue A1" && now_a->program.program_frame == 20);
    assert(now_b && now_b->title == "Cue B1" && now_b->program.program_frame == 0);
    assert(r.tune(&h.api, std::nullopt) == Result::ok);
    h.clock += 15;
    assert(!r.current(&h.api) && h.muted(1) && h.muted(2));
    assert(r.observe(&h.api, 0)->program.program_frame == 35);
    assert(r.tune(&h.api, 0) == Result::ok);
    assert(r.current(&h.api)->program.program_frame == 35);
    assert(h.binds == 2 && h.invalid_transport == 0);
}

void hover_cancel_commit_without_retune() {
    Host h;
    Controller r(catalog());
    expect_start(h, r);
    assert(r.set_cabin_active(&h.api, true) == Result::ok);
    assert(r.tune(&h.api, 0) == Result::ok);
    auto writes = h.writes.size();
    assert(r.open_selector());
    assert(r.hover(1));
    assert(r.preview(&h.api)->station_label == "Fixture B");
    h.clock += 80;
    assert(r.preview(&h.api)->title == "Cue B2");
    assert(r.current(&h.api)->station_label == "Fixture A");
    assert(h.writes.size() == writes && h.binds == 2);
    r.cancel_selector();
    assert(!r.preview(&h.api) && r.tuned() == radio::Selection{0});
    assert(h.writes.size() == writes);
    assert(r.open_selector() && r.hover(1));
    assert(r.commit_selector(&h.api) == Result::ok);
    assert(!r.selector_open() && r.tuned() == radio::Selection{1});
    assert(r.current(&h.api)->program.program_frame == 110);
    assert(h.writes.size() == writes + 2 && h.invalid_transport == 0);
}

void off_cabin_volume_and_next() {
    Host h;
    Controller r(catalog());
    expect_start(h, r);
    assert(r.next(&h.api) == Result::ok && h.writes.empty());  // Off -> A, muted cabin.
    assert(r.set_volume(&h.api, .45F) == Result::ok && h.writes.empty());
    assert(r.set_cabin_active(&h.api, true) == Result::ok);
    assert(h.emitters[1].gain == .45F);
    auto writes = h.writes.size();
    assert(r.tune(&h.api, 0) == Result::ok && h.writes.size() == writes);
    assert(r.set_cabin_active(&h.api, false) == Result::ok && h.muted(1));
    h.clock += 70;
    assert(r.current(&h.api)->program.program_frame == 70);
    assert(r.set_cabin_active(&h.api, true) == Result::ok);
    assert(h.emitters[1].gain == .45F && r.current(&h.api)->program.program_frame == 70);
    assert(r.set_volume(&h.api, 0) == Result::ok && h.muted(1));
    assert(r.next(&h.api) == Result::ok && h.muted(2));  // A -> B
    assert(r.set_volume(&h.api, .5F) == Result::ok && h.emitters[2].gain == .5F);
    assert(r.next(&h.api) == Result::ok && !r.tuned() && h.muted(2));  // B -> Off
    assert(h.binds == 2 && h.invalid_transport == 0);
}

void legacy_host_and_missing_slot() {
    Host h;
    Controller r(catalog());
    h.api.size = offsetof(sdk::HostApi, set_audio_program_listener_relative);
    assert(r.start(&h.api) == Result::unsupported_host && h.binds == 0);
    h.api.size = sizeof(h.api);
    h.api.set_audio_program_listener_relative = nullptr;
    assert(r.start(&h.api) == Result::unsupported_host && h.binds == 0);
    assert(h.writes.empty());
}

void invalid_catalog_no_writes() {
    Host h;
    auto a = catalog(); a[1].output = a[0].output;
    Controller duplicate(std::move(a));
    assert(duplicate.start(&h.api) == Result::invalid_catalog);
    auto b = catalog(); b[1].cues[0].entity = b[0].output;
    Controller cross(std::move(b));
    assert(cross.start(&h.api) == Result::invalid_catalog);
    auto c = catalog(); c[0].cues.clear();
    Controller empty(std::move(c));
    assert(empty.start(&h.api) == Result::invalid_catalog);
    auto d = catalog(); d[0].cues[0].entity = {};
    Controller nil(std::move(d));
    assert(nil.start(&h.api) == Result::invalid_catalog);
    auto e = catalog(); e[0].cues.resize(Controller::max_cues_per_station + 1);
    Controller too_many(std::move(e));
    assert(too_many.start(&h.api) == Result::invalid_catalog);
    assert(h.binds == 0 && h.writes.empty());
}

void own_output_allowed_as_cue() {
    Host h;
    auto c = catalog();
    c[0].cues[0].entity = c[0].output;
    Controller r(std::move(c));
    expect_start(h, r);
    assert(h.programs[1].cues[0] == 1);
}

void preexisting_program_and_audible_unrelated_source() {
    Host h;
    h.programs[2] = Program{{13}, 0, false};
    Controller r(catalog());
    assert(r.start(&h.api) == Result::scene_not_owned);
    assert(h.binds == 0 && h.writes.empty());
    h.programs.clear();
    h.emitters[14].playing = true;
    h.emitters[14].gain = .7F;
    assert(r.start(&h.api) == Result::scene_not_owned);
    assert(h.binds == 0 && h.writes.empty() && h.emitters[14].gain == .7F);
}

void missing_source_blocks_before_bind() {
    Host h;
    h.emitters.erase(14);
    Controller r(catalog());
    assert(r.start(&h.api) == Result::unavailable);
    assert(h.binds == 0 && h.writes.empty());
}

void bind_failure_faults_no_rebind() {
    Host h;
    h.fail_bind = 2;
    Controller r(catalog());
    assert(r.start(&h.api) == Result::host_failure);
    assert(r.state() == State::faulted && h.binds == 2);
    assert(h.muted(1) && h.muted(2));
    assert(r.start(&h.api) == Result::not_ready && h.binds == 2);
    assert(r.tune(&h.api, 0) == Result::not_ready);
    assert(r.close(&h.api) == Result::ok);
}

void relative_failure_faults_safely() {
    Host h;
    h.fail_relative = 2;
    Controller r(catalog());
    assert(r.start(&h.api) == Result::host_failure);
    assert(r.state() == State::faulted && h.binds == 2);
    assert(h.muted(1) && h.muted(2) && h.invalid_transport == 0);
}

void no_stale_metadata_or_retune_on_invalid_snapshot() {
    Host h;
    Controller r(catalog());
    expect_start(h, r);
    assert(r.set_cabin_active(&h.api, true) == Result::ok);
    assert(r.tune(&h.api, 0) == Result::ok);
    const auto writes = h.writes.size();
    h.malformed_read = 2;
    assert(r.open_selector() && r.hover(1));
    assert(!r.preview(&h.api));
    assert(r.commit_selector(&h.api) == Result::unavailable);
    assert(r.tuned() == radio::Selection{0} && h.writes.size() == writes && !h.muted(1));
    h.fail_read = 1;
    assert(!r.current(&h.api));
}

void invalid_input_and_wrong_host() {
    Host h, other;
    Controller r(catalog());
    expect_start(h, r);
    assert(!r.hover(1) && !r.preview(&h.api));
    assert(r.open_selector() && !r.hover(10));
    assert(r.tune(&h.api, 10) == Result::invalid_selection);
    assert(r.set_volume(&h.api, -1) == Result::invalid_volume);
    assert(r.set_volume(&h.api, std::numeric_limits<float>::quiet_NaN()) == Result::invalid_volume);
    assert(r.tune(&other.api, 0) == Result::unsupported_host);
    assert(!r.observe(&other.api, 0) && h.writes.empty() && other.writes.empty());
}

void failed_mute_never_enables_new_output() {
    Host h;
    Controller r(catalog());
    expect_start(h, r);
    assert(r.set_cabin_active(&h.api, true) == Result::ok);
    assert(r.tune(&h.api, 0) == Result::ok);
    h.fail_control = 1;
    auto writes = h.writes.size();
    assert(r.tune(&h.api, 1) == Result::host_failure);
    assert(r.state() == State::faulted && !r.tuned() && h.muted(2));
    for (auto i = writes; i < h.writes.size(); ++i)
        assert(h.writes[i].gain == 0);  // No gain-up attempted after failed mute.
    h.fail_control = 0;
    assert(r.close(&h.api) == Result::ok && h.muted(1));
}

void gain_failure_faults_both_muted() {
    Host h;
    Controller r(catalog());
    expect_start(h, r);
    assert(r.set_cabin_active(&h.api, true) == Result::ok);
    assert(r.tune(&h.api, 0) == Result::ok);
    h.fail_control = 2;
    assert(r.tune(&h.api, 1) == Result::host_failure);
    assert(r.state() == State::faulted && !r.tuned());
    assert(h.muted(1) && h.muted(2));
    // A failed cleanup cannot be reported as a successful close.
    assert(r.close(&h.api) == Result::host_failure);
}

void no_control_of_program_that_disappeared() {
    Host h;
    Controller r(catalog());
    expect_start(h, r);
    assert(r.set_cabin_active(&h.api, true) == Result::ok);
    assert(r.tune(&h.api, 0) == Result::ok);
    h.programs.erase(1);
    const auto writes = h.writes.size();
    assert(r.set_volume(&h.api, .5F) == Result::host_failure);
    for (auto i = writes; i < h.writes.size(); ++i)
        assert(h.writes[i].emitter != 1);
    assert(r.state() == State::faulted && h.invalid_transport == 0);
}

void close_mutes_only_owned_programs() {
    Host h;
    h.emitters[3].gain = .8F;
    Controller r(catalog());
    expect_start(h, r);
    assert(r.set_cabin_active(&h.api, true) == Result::ok);
    assert(r.tune(&h.api, 0) == Result::ok);
    assert(r.close(&h.api) == Result::ok && r.state() == State::closed);
    assert(h.emitters[3].gain == .8F && h.muted(1) && h.muted(2));
    assert(h.invalid_transport == 0 && h.binds == 2);
}

}  // namespace

int main() {
    initial_binding();
    independent_clock_and_metadata();
    hover_cancel_commit_without_retune();
    off_cabin_volume_and_next();
    legacy_host_and_missing_slot();
    invalid_catalog_no_writes();
    own_output_allowed_as_cue();
    preexisting_program_and_audible_unrelated_source();
    missing_source_blocks_before_bind();
    bind_failure_faults_no_rebind();
    relative_failure_faults_safely();
    no_stale_metadata_or_retune_on_invalid_snapshot();
    invalid_input_and_wrong_host();
    failed_mute_never_enables_new_output();
    gain_failure_faults_both_muted();
    no_control_of_program_that_disappeared();
    close_mutes_only_owned_programs();
    std::cout << "17/17 synthetic radio scenarios passed\n";
}
