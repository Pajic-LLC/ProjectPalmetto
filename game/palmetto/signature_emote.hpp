#pragma once
#include "context_controls.hpp"
#include "vice_bridge.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#if defined(__has_include) && __has_include(<vice/runtime/stick_chord.hpp>)
#include <vice/runtime/stick_chord.hpp>
#define PALMETTO_HAS_REVIEWED_STICK_CHORD 1
#else
#define PALMETTO_HAS_REVIEWED_STICK_CHORD 0
#endif
#include <optional>
#include <span>
#include <string_view>

namespace palmetto {
namespace sdk=vice::runtime::module;
// Public opt-in admission for the character signature emote.
// A scene enables this explicitly and supplies its own cooked rig catalog.
// Private rig digests and owner bindings are intentionally not part of the public source.
struct SignatureEmoteAdmission {
    bool enabled=false;
    bool reviewed_stationary_tap=false,reviewed_held_loop=false,reviewed_endpoints=false;
    std::string_view expected_rig_sha256{};
    std::string_view actual_rig_sha256{};
};
inline bool signature_requested(const SignatureEmoteAdmission& a) noexcept {
    return a.enabled||a.reviewed_stationary_tap||a.reviewed_held_loop||a.reviewed_endpoints||!a.expected_rig_sha256.empty();
}
struct SignatureClip { std::uint32_t index=0,ticks=0;std::string_view name{}; };
struct SignatureClips { SignatureClip tap{},enter{},loop{},recover{}; };
inline std::optional<SignatureClips> signature_catalog(std::span<const NamedClip> catalog,
        const SignatureEmoteAdmission& admission) noexcept {
    if(!admission.enabled&&!(admission.reviewed_stationary_tap&&admission.reviewed_held_loop&&admission.reviewed_endpoints))return {};
    if(!admission.expected_rig_sha256.empty()&&admission.expected_rig_sha256!=admission.actual_rig_sha256)return {};
    const auto find_clip=[&](std::string_view primary,std::string_view fallback,std::uint32_t ticks)->std::optional<SignatureClip>{
        std::optional<NamedClip> found;
        for(const auto& c:catalog)if(c.name==primary){if(found)return {};found=c;}
        if(!found)for(const auto& c:catalog)if(c.name==fallback){if(found)return {};found=c;}
        if(!found||!std::isfinite(found->duration_seconds)||std::abs(found->duration_seconds*120.0-ticks)>.401)return {};
        return SignatureClip{found->index,ticks,found->name};
    };
    const auto tap=find_clip("Signature_Emote_Tap_Wrist","Signature_Emote_Tap",60);
    const auto enter=find_clip("Signature_Emote_Enter_Wrist","Signature_Emote_Enter",24);
    const auto loop=find_clip("Signature_Emote_Loop_Wrist","Signature_Emote_Loop",196);
    const auto recover=find_clip("Signature_Emote_Recover_Wrist","Signature_Emote_Recover",30);
    if(!tap||!enter||!loop||!recover)return {};
    return SignatureClips{*tap,*enter,*loop,*recover};
}

#if PALMETTO_HAS_REVIEWED_STICK_CHORD
class SignatureEmotePort final {
public:
    enum class Phase : std::uint8_t {idle,pending,tap,enter,loop,blend,recover};
private:
    sdk::StickChord chord_{sdk::StickChordTiming::cosmetic};
    std::optional<SignatureClips> clips_;
    Phase phase_=Phase::idle;
    unsigned elapsed_=0;
    bool released_enter_=false,enter_phase_=false,played_=false;
    static constexpr unsigned hold_ticks=15,blend_ticks=8;
    void enter(Phase p) noexcept {phase_=p;elapsed_=0;enter_phase_=true;}
    void reset_phase() noexcept {phase_=Phase::idle;elapsed_=0;released_enter_=false;enter_phase_=played_=false;}
    static bool name_matches(const sdk::AnimationSnapshot& a,SignatureClip c) noexcept {
        const auto end=std::find(std::begin(a.clip_name),std::end(a.clip_name),'\0');
        return end!=std::end(a.clip_name)&&std::string_view(a.clip_name,static_cast<std::size_t>(end-a.clip_name))==c.name&&
            a.size>=sizeof(a)&&a.node_count!=0&&a.part_count!=0&&a.clip==c.index&&a.playing<=1&&a.looping<=1&&
            std::isfinite(a.time)&&std::isfinite(a.duration)&&a.time>=0&&a.time<=a.duration+.00001&&
            std::abs(a.duration*120.0-c.ticks)<=.001&&a.rate==1.F;
    }
    static bool current(sdk::Context& ctx,sdk::EntityId actor,SignatureClip clip,sdk::AnimationSnapshot& a) noexcept {
        return ctx.read_animation(actor,a)==sdk::Result::success&&name_matches(a,clip);
    }
    static bool select(sdk::Context& ctx,sdk::EntityId actor,SignatureClip clip,bool loop,bool restart) noexcept {
        if(ctx.control_animation(actor,clip.index,1,true,loop,restart)!=sdk::Result::success)return false;
        sdk::AnimationSnapshot a{};return current(ctx,actor,clip,a)&&a.playing==1&&a.looping==static_cast<unsigned>(loop)&&(!restart||a.time<=.00001);
    }
    static bool still_eligible(const CharacterObservation& observed,const ContextActions& actions,const ContextIntent& context) noexcept {
        const auto& move=actions.movement;const auto& motion=context.movement;
        return actions.active&&!actions.device_lost&&move.focused&&!actions.focus_held&&!actions.a_held&&
            !actions.a_pressed&&!actions.a_released&&!actions.b_pressed&&!move.sprint&&!move.tail_brace&&
            !move.hop_pressed&&!move.interact_pressed&&!move.kick_pressed&&finite(move.move)&&magnitude(move.move)<=.15F&&
            settled(observed)&&std::abs(observed.vertical_velocity)<=.15F&&magnitude(observed.measured_velocity)<=.30F&&
            context.hint==ContextHint::on_foot&&!context.focus.held&&!context.focus.target&&!context.charging&&
            context.strike.kind==StrikeKind::none&&context.strike.phase==StrikePhase::idle&&!context.strike.lock_motion&&!context.strike.target&&
            motion.owner==ControlOwner::character&&motion.anchor==CameraAnchor::character&&motion.mount==MountIntent::none&&
            motion.send_character&&motion.cue==MotionCue::idle&&motion.jump_speed==0&&!motion.tail_braced&&!motion.landed&&
            finite(motion.desired)&&magnitude(motion.desired)<=.30F;
    }
public:
    void configure(std::span<const NamedClip> catalog,const SignatureEmoteAdmission& admission,const sdk::HostApi* host=nullptr) noexcept {
        chord_.reset_input_session();reset_phase();
        clips_=signature_catalog(catalog,admission);
        if(host&&(host->size<offsetof(sdk::HostApi,read_gamepad)+sizeof(host->read_gamepad)||!host->read_gamepad||
           !host->control_animation||!host->read_animation||!host->control_animation_mix))clips_.reset();
    }
    bool available() const noexcept{return clips_.has_value();}
    Phase phase() const noexcept{return phase_;}
    bool competing() const noexcept{return phase_!=Phase::idle;}
    // Same sample already accepted by SharedNativePad; no second poll or fake
    // click. Eligibility is checked before choosing Tap vs Hold, then again
    // before any actual animation write. Ordinary movement and modal X win.
    void step(const sdk::GamepadSnapshot& trusted,std::uint64_t timestamp,bool controller_ready,bool modal,
              const CharacterObservation& observed,const ContextActions& actions,const ContextIntent& context) noexcept {
        if(!available())return;
        const bool extra_button=((trusted.buttons|trusted.pressed|trusted.released)&~sdk::stick_click_mask)!=0;
        const bool raw_cancel=trusted.left_trigger>.15F||trusted.right_trigger>.5F||
            std::hypot(trusted.left_x,trusted.left_y)>.15F;
        const bool ready=controller_ready&&!modal&&!extra_button&&!raw_cancel&&still_eligible(observed,actions,context);
        // Exact observed monotonic timestamp. Equal, reversed or gapped
        // timestamps/packets are rejected by the reviewed shared chord.
        const auto chord=chord_.step(trusted,timestamp,!ready&&competing(),ready);
        if(!ready||chord.cancelled){reset_phase();return;}
        if(!chord.accepted_update)return;
        switch(phase_){
            case Phase::idle:
                if(chord.chord_started&&chord.chord_held){enter(Phase::pending);elapsed_=1;}
                break;
            case Phase::pending:
                if(chord.chord_released){enter(Phase::tap);break;}
                if(!chord.chord_held){reset_phase();break;}
                if(++elapsed_>=hold_ticks)enter(Phase::enter);
                break;
            case Phase::enter:
                if(chord.chord_released)released_enter_=true;
                else if(!released_enter_&&!chord.chord_held){reset_phase();break;}
                break;
            case Phase::loop:
                if(chord.chord_released)enter(Phase::blend);
                else if(!chord.chord_held)reset_phase();
                break;
            case Phase::tap:case Phase::blend:case Phase::recover:
                // New stick clicks during an ongoing one-shot never restart.
                break;
        }
    }
    // Optional keyboard trigger (Key::k on foot) driving the same tap/enter/loop/recover machine.
    bool key_was_held_=false;
    void step_keyboard(bool held,bool modal,const CharacterObservation& observed,const ContextActions& actions,const ContextIntent& context) noexcept {
        if(!available())return;
        const bool ready=!modal&&still_eligible(observed,actions,context);
        const bool started=held&&!key_was_held_;
        const bool released=!held&&key_was_held_;
        key_was_held_=held;
        if(!ready){reset_phase();return;}
        switch(phase_){
            case Phase::idle:
                if(started&&held){enter(Phase::pending);elapsed_=1;}
                break;
            case Phase::pending:
                if(released){enter(Phase::tap);break;}
                if(!held){reset_phase();break;}
                if(++elapsed_>=hold_ticks)enter(Phase::enter);
                break;
            case Phase::enter:
                if(released)released_enter_=true;
                else if(!released_enter_&&!held){reset_phase();break;}
                break;
            case Phase::loop:
                if(released)enter(Phase::blend);
                else if(!held)reset_phase();
                break;
            case Phase::tap:case Phase::blend:case Phase::recover:
                break;
        }
    }
    // Explicit focus/device/scene interruption: do not synthesize a release
    // or a recovery clip. Current writable normal locomotion takes priority.
    void cancel_input() noexcept {chord_.reset_input_session();reset_phase();key_was_held_=false;}
    bool cancel_visual(sdk::Context& ctx,const vice_bridge::Observation& observation,std::uint32_t idle) noexcept {
        const bool had=played_;
        cancel_input();
        if(had&&usable(observation.game)&&!observation.game.attached&&vice_bridge::present(observation.actor))
            (void)ctx.control_animation(observation.actor,idle,1,true,true,true);
        return had;
    }
    // Return true only while this path owns actual animation playback. Keep
    // normal movement/physics active. A rejected write or missing live clip
    // readback releases immediately to the ordinary animation router.
    bool present(sdk::Context& ctx,const vice_bridge::Observation& observed) noexcept {
        if(!available()||phase_==Phase::idle||phase_==Phase::pending)return false;
        if(!settled(observed.game)||std::abs(observed.game.vertical_velocity)>.15F||magnitude(observed.game.measured_velocity)>.30F||
           !vice_bridge::present(observed.actor)){reset_phase();return false;}
        const auto actor=observed.actor;const auto b=*clips_;
        const auto fail=[&](){reset_phase();return false;};
        const auto start=[&](SignatureClip clip,bool loop){ if(!select(ctx,actor,clip,loop,true))return fail();enter_phase_=false;elapsed_=0;played_=true;return true; };
        sdk::AnimationSnapshot a{};
        switch(phase_){
            case Phase::tap:case Phase::enter:case Phase::recover:{
                const auto clip=phase_==Phase::tap?b.tap:phase_==Phase::enter?b.enter:b.recover;
                if(enter_phase_)return start(clip,false);
                if(!current(ctx,actor,clip,a)||a.looping||++elapsed_>clip.ticks+2)return fail();
                if(a.time>=a.duration-.00001){
                    if(phase_==Phase::enter){enter(released_enter_?Phase::recover:Phase::loop);
                        return start(released_enter_?b.recover:b.loop,!released_enter_);}
                    return fail(); // one-shot ends on exact authored Idle pose
                }
                if(!a.playing)return fail();
                return true;
            }
            case Phase::loop:
                if(enter_phase_)return start(b.loop,true);
                if(!current(ctx,actor,b.loop,a)||!a.playing||!a.looping)return fail();
                return true;
            case Phase::blend:{
                if(!current(ctx,actor,b.loop,a)||!a.playing||!a.looping)return fail();
                if(enter_phase_){
                    // Reset stale secondary clip/time explicitly; preserve
                    // actual primary loop time (no guessed release phase).
                    if(ctx.control_animation_mix(actor,b.loop.index,b.loop.index,0,1)!=sdk::Result::success)return fail();
                    enter_phase_=false;elapsed_=0;
                }
                if(elapsed_<blend_ticks){
                    const float t=static_cast<float>(++elapsed_)/blend_ticks;
                    const float w=t*t*(3-2*t);
                    if(ctx.control_animation_mix(actor,b.loop.index,b.recover.index,w,1)!=sdk::Result::success)return fail();
                    return true;
                }
                // Engine's real mix implementation promotes the previously
                // blended clip with its sampled time, then control_animation
                // with restart=false disables looping without resetting it.
                if(ctx.control_animation_mix(actor,b.recover.index,b.loop.index,0,1)!=sdk::Result::success||
                   !select(ctx,actor,b.recover,false,false)||!current(ctx,actor,b.recover,a)||
                   std::abs(a.time-static_cast<double>(blend_ticks)/120.0)>.0002)return fail();
                phase_=Phase::recover;enter_phase_=false;elapsed_=blend_ticks;return true;
            }
            default:return false;
        }
    }
};
#else
class SignatureEmotePort final {
public:
    void configure(std::span<const NamedClip>,const SignatureEmoteAdmission&,const sdk::HostApi*) noexcept {}
    bool available()const noexcept{return false;} bool competing()const noexcept{return false;}
    void cancel_input()noexcept{}
    bool cancel_visual(sdk::Context&,const vice_bridge::Observation&,std::uint32_t)noexcept{return false;}
    bool present(sdk::Context&,const vice_bridge::Observation&)noexcept{return false;}
};
#endif
} // namespace palmetto
