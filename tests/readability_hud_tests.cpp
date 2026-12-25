#include <palmetto/readability_hud.hpp>

#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
using namespace palmetto;
namespace hud = palmetto::hud;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(std::string(__func__) + ":" + std::to_string(__LINE__) + " " #x); } while (false)

hud::Options active() { auto opts=hud::Options{};opts.presentation_active=true;opts.bindings_available=true;opts.strike_actions_available=true;return opts; }
ContextIntent foot(ContextHint hint=ContextHint::on_foot) {
    ContextIntent i{};
    i.hint=hint;
    i.movement.owner=ControlOwner::character;
    i.movement.anchor=CameraAnchor::character;
    return i;
}
ContextIntent focus(ContextHint hint=ContextHint::focusing_target) {
    auto i=foot(hint);
    i.focus={true,7,{0,2}};
    return i;
}
ContextIntent charging(float amount) {
    auto i=focus(ContextHint::charging);
    i.charging=true;
    i.charge_fraction=amount;
    i.movement.cue=MotionCue::kick_charge;
    return i;
}
ContextIntent striking() {
    auto i=focus(ContextHint::striking);
    i.strike={StrikeKind::kick,StrikePhase::windup,7,true,0.5F,0,std::nullopt};
    return i;
}
ContextIntent mounted() {
    ContextIntent i{};
    i.hint=ContextHint::vehicle;
    i.movement.owner=ControlOwner::vehicle;
    i.movement.anchor=CameraAnchor::carrier;
    return i;
}
void hidden(const hud::State& s) {
    CHECK(s.mode==hud::Mode::hidden && !s.marker && !s.meter && s.prompt_count==0);
}
void prompt(const hud::State& s,std::size_t n,hud::Action action,hud::Gesture gesture) {
    CHECK(n<s.prompt_count);
    CHECK((s.prompts[n]==hud::Prompt{action,gesture}));
}

void test_hidden_when_inactive_or_unavailable() {
    auto options=active();options.presentation_active=false;
    hidden(hud::derive(charging(1),options));
    auto i=focus();i.hint=ContextHint::unavailable;
    hidden(hud::derive(i,active()));
}
void test_walk_compact_semantic_hints() {
    auto s=hud::derive(foot(),active());
    CHECK(s.mode==hud::Mode::on_foot&&s.prompt_count==2&&!s.marker&&!s.meter);
    prompt(s,0,hud::Action::hop,hud::Gesture::press);
    prompt(s,1,hud::Action::focus,hud::Gesture::hold);
    auto opts=active();opts.vehicle_candidate=true;
    s=hud::derive(foot(),opts);
    CHECK(s.prompt_count==2);
    prompt(s,1,hud::Action::enter_vehicle,hud::Gesture::press);
}
void test_unknown_bindings_do_not_invent_glyphs() {
    auto opts=active();opts.bindings_available=false;
    const auto s=hud::derive(charging(0.7F),opts);
    CHECK(s.mode==hud::Mode::charge && s.marker && s.meter && s.prompt_count==0);
}
void test_no_focus_target_no_attack_hints() {
    auto i=foot(ContextHint::focusing_no_target);i.focus.held=true;
    const auto s=hud::derive(i,active());
    CHECK(s.mode==hud::Mode::focus_empty&&!s.marker&&!s.meter&&s.prompt_count==1);
    prompt(s,0,hud::Action::release_focus,hud::Gesture::release);
}
void test_focus_target_single_marker_two_actions() {
    const auto s=hud::derive(focus(),active());
    CHECK(s.mode==hud::Mode::focus_ready && s.marker && s.marker->target==7);
    CHECK(s.marker->tone==hud::MarkerTone::focused&&!s.meter&&s.prompt_count==2);
    prompt(s,0,hud::Action::kick,hud::Gesture::tap_or_hold);
    prompt(s,1,hud::Action::box,hud::Gesture::press);
}
void test_visible_focus_does_not_imply_action_ready() {
    hud::Options opts{};opts.presentation_active=opts.bindings_available=true;
    const auto s=hud::derive(focus(),opts);
    CHECK(s.mode==hud::Mode::focus_wait&&s.marker&&s.marker->target==7&&!s.meter);
    CHECK(s.prompt_count==1);
    prompt(s,0,hud::Action::release_focus,hud::Gesture::release);
    opts.strike_actions_available=true;
    CHECK(hud::derive(focus(),opts).mode==hud::Mode::focus_ready);
}
void test_charge_exact_fraction_and_full_state() {
    for (float amount:{0.0F,0.1F,0.4F,0.8F,1.0F}) {
        const auto s=hud::derive(charging(amount),active());
        CHECK(s.mode==hud::Mode::charge&&s.meter&&s.meter->fraction==amount);
        CHECK(s.meter->full==(amount==1)&&s.marker&&s.marker->tone==hud::MarkerTone::charging);
        CHECK(s.prompt_count==2);
        prompt(s,0,hud::Action::release_kick,hud::Gesture::release);
        prompt(s,1,hud::Action::release_focus,hud::Gesture::release);
    }
}
void test_locked_strike_no_new_attack_or_meter() {
    for(auto kind:{StrikeKind::punch,StrikeKind::kick})
        for(auto phase:{StrikePhase::windup,StrikePhase::accent,StrikePhase::recovery}) {
            auto i=striking();i.strike.kind=kind;i.strike.phase=phase;
            const auto s=hud::derive(i,active());
            CHECK(s.mode==hud::Mode::striking&&s.marker&&s.marker->tone==hud::MarkerTone::striking);
            CHECK(!s.meter&&s.prompt_count==1);
            prompt(s,0,hud::Action::release_focus,hud::Gesture::release);
        }
}
void test_malformed_context_rejects_not_clamps() {
    for(float bad:{-0.1F,1.1F,std::numeric_limits<float>::infinity(),
                   std::numeric_limits<float>::quiet_NaN()})
        hidden(hud::derive(charging(bad),active()));
    auto f=focus();f.focus.target=0;hidden(hud::derive(f,active()));
    f=focus();f.focus.relative.x=std::numeric_limits<float>::quiet_NaN();
    hidden(hud::derive(f,active()));
    f=focus();f.focus.held=false;hidden(hud::derive(f,active()));
    f=striking();f.strike.target=99;hidden(hud::derive(f,active()));
    f=striking();f.strike.phase=StrikePhase::idle;hidden(hud::derive(f,active()));
    f=charging(.5F);f.charging=false;hidden(hud::derive(f,active()));
    f=focus();f.movement.owner=ControlOwner::vehicle;hidden(hud::derive(f,active()));
    f=foot();f.hint=static_cast<ContextHint>(255);hidden(hud::derive(f,active()));
}
void test_mount_request_not_attachment() {
    auto i=foot();i.movement.mount=MountIntent::enter;
    auto opts=active();opts.vehicle_candidate=true;
    hidden(hud::derive(i,opts));
    i=mounted();i.movement.mount=MountIntent::exit;
    hidden(hud::derive(i,opts));
}
void test_vehicle_context_no_foot_hints() {
    auto i=mounted();auto opts=active();
    auto s=hud::derive(i,opts);CHECK(s.mode==hud::Mode::vehicle&&s.prompt_count==1);
    CHECK(!s.marker&&!s.meter);
    prompt(s,0,hud::Action::exit_vehicle,hud::Gesture::press);
    opts.radio_available=true;s=hud::derive(i,opts);
    CHECK(s.prompt_count==2);
    prompt(s,1,hud::Action::open_radio,hud::Gesture::hold);
}
void test_radio_picker_owns_all_hint_slots() {
    auto opts=active();opts.radio_available=opts.radio_selector_open=true;
    const auto s=hud::derive(mounted(),opts);
    CHECK(s.mode==hud::Mode::radio&&!s.marker&&!s.meter&&s.prompt_count==3);
    prompt(s,0,hud::Action::confirm_radio,hud::Gesture::release);
    prompt(s,1,hud::Action::cancel_radio,hud::Gesture::press);
    prompt(s,2,hud::Action::radio_off,hud::Gesture::press);
    opts.radio_available=false;
    const auto stale=hud::derive(mounted(),opts);
    CHECK(stale.mode==hud::Mode::vehicle&&stale.prompt_count==1);
    // Even a stale external radio flag cannot override the on-foot context.
    CHECK(hud::derive(foot(),opts).mode==hud::Mode::on_foot);
}

CharacterObservation ground() {
    CharacterObservation o{};o.available=true;o.support=Support::walkable;return o;
}
FocusCandidates targets() {
    FocusCandidates c{};c[0]={9,{0,2},true,true};return c;
}
NpcOverlaps contacts() {
    NpcOverlaps c{};c[0]={9,true,true};return c;
}
ContextIntent step(ContextSession& s,ContextActions a,FocusCandidates c=targets(),
                   CharacterObservation o=ground()) {
    return s.step(a,o,{0,1},c,contacts());
}
void test_live_context_charge_and_release_mapping() {
    ContextSession session; ContextActions a{};a.focus_held=true;
    const auto focused=step(session,a);
    auto s=hud::derive(focused,active());
    CHECK(s.mode==hud::Mode::focus_ready&&s.marker->target==9);
    a.a_pressed=a.a_held=true;
    auto i=step(session,a);s=hud::derive(i,active());
    CHECK(i.charging&&s.mode==hud::Mode::charge&&s.meter->fraction==i.charge_fraction);
    a.a_pressed=false;
    for(unsigned n=0;n<120;++n) {
        i=step(session,a);s=hud::derive(i,active());
        CHECK(s.mode==hud::Mode::charge&&s.meter->fraction==i.charge_fraction);
    }
    CHECK(s.meter->full);
    a.a_held=false;a.a_released=true;
    i=step(session,a);s=hud::derive(i,active());
    CHECK(i.strike.kind==StrikeKind::kick&&s.mode==hud::Mode::striking&&!s.meter);
    a.a_released=false;a.focus_held=false;
    i=step(session,a);s=hud::derive(i,active());
    CHECK(s.mode==hud::Mode::on_foot&&!s.marker&&!s.meter);
}
void test_live_target_loss_removes_marker_and_meter() {
    ContextSession session;ContextActions a{};a.focus_held=a.a_pressed=a.a_held=true;
    const auto started=hud::derive(step(session,a),active());
    CHECK(started.mode==hud::Mode::charge&&started.marker&&started.meter);
    auto c=targets();c[0].visible=false;a.a_pressed=false;
    const auto lost=hud::derive(step(session,a,c),active());
    CHECK(lost.mode==hud::Mode::focus_empty&&!lost.marker&&!lost.meter);
    a.a_held=false;a.a_released=true;
    const auto stale=hud::derive(step(session,a),active());
    CHECK(stale.mode==hud::Mode::focus_empty&&!stale.meter&&!stale.marker);
}
void test_live_device_loss_hides_all_context() {
    ContextSession session;ContextActions a{};a.focus_held=a.a_pressed=a.a_held=true;
    CHECK(hud::derive(step(session,a),active()).mode==hud::Mode::charge);
    a.a_pressed=false;a.device_lost=true;
    auto lost=step(session,a);
    hidden(hud::derive(lost,active()));
    hidden(hud::derive(lost,{}));
}
void test_live_attachment_uses_vehicle_only() {
    ContextSession session;ContextActions input{};
    auto o=ground();o.attached=true;o.support=Support::unsupported;
    auto opts=active();opts.radio_selector_open=opts.radio_available=true;
    const auto i=step(session,input,targets(),o);
    const auto s=hud::derive(i,opts);
    CHECK(i.hint==ContextHint::vehicle&&s.mode==hud::Mode::radio);
    CHECK(!s.marker&&!s.meter&&s.prompt_count==3);
}
void test_all_intents_bounded_and_unique() {
    auto empty=foot(ContextHint::focusing_no_target);empty.focus.held=true;
    const std::array inputs={foot(),focus(),empty,charging(.25F),striking(),mounted()};
    for(const auto& i:inputs){
        auto opts=active();opts.radio_available=opts.radio_selector_open=true;
        const auto s=hud::derive(i,opts);
        CHECK(s.prompt_count<=(s.mode==hud::Mode::radio?3U:2U));
        for(std::size_t a=0;a<s.prompt_count;++a)
            for(std::size_t b=0;b<a;++b)
                CHECK(s.prompts[a].action!=s.prompts[b].action);
    }
}
} // namespace

int main() {
    const std::array tests={test_hidden_when_inactive_or_unavailable,test_walk_compact_semantic_hints,
        test_unknown_bindings_do_not_invent_glyphs,test_no_focus_target_no_attack_hints,
        test_focus_target_single_marker_two_actions,test_visible_focus_does_not_imply_action_ready,test_charge_exact_fraction_and_full_state,
        test_locked_strike_no_new_attack_or_meter,test_malformed_context_rejects_not_clamps,
        test_mount_request_not_attachment,test_vehicle_context_no_foot_hints,
        test_radio_picker_owns_all_hint_slots,test_live_context_charge_and_release_mapping,
        test_live_target_loss_removes_marker_and_meter,test_live_device_loss_hides_all_context,
        test_live_attachment_uses_vehicle_only,test_all_intents_bounded_and_unique};
    unsigned count=0;
    for(auto test:tests) {
        try {test();++count;}
        catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    std::cout<<count<<" HUD semantic state cases passed (no drawn HUD or native engine)\n";
}
