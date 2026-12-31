#pragma once
#include "arcade_reactions.hpp"
#if defined(__has_include) && __has_include(<vice/runtime/explicit_foot_pace.hpp>)
#include <vice/runtime/explicit_foot_pace.hpp>
#else
namespace palmetto::shared_walk {
enum class FootPace : std::uint8_t { walk, jog, sprint };
struct PaceButton { bool held=false, pressed=false, released=false; };
class RepeatedPressPace {
    static constexpr unsigned tap_hold_limit=36, tap_gap_limit=48, sprint_timeout=54;
    unsigned held_ticks_=0, age_since_tap_=tap_gap_limit+1, sprint_left_=0;
    bool previous_held_=false, blocked_=false, press_admitted_=false;
    void forget() noexcept { held_ticks_=0; age_since_tap_=tap_gap_limit+1; sprint_left_=0; press_admitted_=false; }
public:
    void reset() noexcept { forget(); previous_held_=blocked_=false; }
    FootPace step(PaceButton in, bool eligible, bool moving) noexcept {
        if(!eligible){ forget(); previous_held_=in.held; blocked_=in.held; return FootPace::walk; }
        if(blocked_){ if(!in.held){ blocked_=false; previous_held_=false; } return FootPace::walk; }
        bool consistent=(in.pressed&&in.released&&!in.held&&!previous_held_)||
            (!in.pressed&&!in.released&&in.held==previous_held_)||
            (in.pressed&&!in.released&&in.held&&!previous_held_)||
            (in.released&&!in.pressed&&!in.held&&previous_held_);
        if(!consistent){ forget(); previous_held_=in.held; blocked_=in.held; return FootPace::walk; }
        if(age_since_tap_<=tap_gap_limit)++age_since_tap_;
        if(sprint_left_)--sprint_left_;
        if(!moving){ age_since_tap_=tap_gap_limit+1; sprint_left_=0; }
        if(in.pressed){
            held_ticks_=0; press_admitted_=moving;
            if(moving&&age_since_tap_<=tap_gap_limit)sprint_left_=sprint_timeout;
        }
        if(in.held)held_ticks_=std::min(held_ticks_+1,tap_hold_limit+1);
        if(in.released){
            if(moving&&press_admitted_&&held_ticks_<=tap_hold_limit)age_since_tap_=0;
            held_ticks_=0; press_admitted_=false;
        }
        previous_held_=in.held;
        if(!moving)return FootPace::walk;
        if(sprint_left_>0)return FootPace::sprint;
        if(in.held)return FootPace::jog;
        return FootPace::walk;
    }
};
}
#endif
#include <array>
#include <optional>
#include <limits>

namespace palmetto {
// Device-neutral semantic actions. Real native pad poller (if available) or
// actual VICE keyboard events supply these. No invented VICE gamepad ABI.
struct ContextActions {
    InputFrame movement{};
    bool active=true,device_lost=false,focus_held=false;
    bool a_held=false,a_pressed=false,a_released=false,b_pressed=false;
};
struct FocusCandidate {NpcId id=0;Planar relative{};bool eligible=false,visible=false;};
using FocusCandidates=std::array<FocusCandidate,8>;
struct FocusIntent {bool held=false;NpcId target=0;Planar relative{};};
class FocusTracker {
    NpcId target_=0;bool wait_release_=false;
    static bool eligible(const FocusCandidate& c,Planar forward) noexcept {
        if(!c.id||!c.eligible||!c.visible||!finite(c.relative)||!finite(forward))return false;
        const float r=magnitude(c.relative),f=magnitude(forward);
        // Fictional camera assistance only: bounded view cone and nearby game entities.
        if(r<0.001F||r>9||f<0.001F)return false;
        return (c.relative.x*forward.x+c.relative.z*forward.z)/(r*f)>=0.25F;
    }
    static bool unique(const FocusCandidates& all,NpcId id) noexcept {
        return std::count_if(all.begin(),all.end(),[&](const auto& c){return c.id==id;})==1;
    }
public:
    void cancel_until_release() noexcept {target_=0;wait_release_=true;}
    FocusIntent step(bool held,bool ready,Planar forward,const FocusCandidates& candidates) noexcept {
        if(!held){target_=0;wait_release_=false;return {};}
        if(!ready){cancel_until_release();return {true,0,{}};}
        if(wait_release_)return {true,0,{}};
        if(target_){
            for(const auto& c:candidates)if(c.id==target_&&unique(candidates,c.id)&&eligible(c,forward))return {true,target_,c.relative};
            cancel_until_release();return {true,0,{}};
        }
        float best=std::numeric_limits<float>::infinity();Planar relative{};
        for(const auto& c:candidates){
            if(!eligible(c,forward)||!unique(candidates,c.id))continue;
            const float dist=magnitude(c.relative);
            if(dist<best||(dist==best&&c.id<target_)){target_=c.id;best=dist;relative=c.relative;}
        }
        return {true,target_,relative};
    }
};

enum class StrikeKind : std::uint8_t { none, punch, kick };
enum class StrikePhase : std::uint8_t { idle, windup, accent, recovery };
struct StrikeParameters {
    KickParameters kick{8,20,32},tap{4,10,16};
    unsigned punch_windup=4,punch_recovery=8,punch_cooldown=14;
    unsigned charge_ticks=96,combo_window_ticks=60;
};
inline bool valid(const StrikeParameters& p) noexcept {
    return valid(p.kick)&&valid(p.tap)&&p.punch_windup>=1&&p.punch_windup<=120&&p.punch_recovery>=1&&p.punch_recovery<=240&&
        p.punch_cooldown>=p.punch_windup+1+p.punch_recovery&&p.punch_cooldown<=600&&p.charge_ticks>=1&&p.charge_ticks<=600&&
        p.combo_window_ticks>=1&&p.combo_window_ticks<=600;
}
struct StrikeIntent {
    StrikeKind kind=StrikeKind::none;StrikePhase phase=StrikePhase::idle;NpcId target=0;
    bool lock_motion=false;float strength=0;unsigned combo=0;
    std::optional<ReactionEvent> reaction;
};
class CartoonStrikes {
    StrikeParameters p_;
    StrikeKind kind_=StrikeKind::none;StrikePhase phase_=StrikePhase::idle;
    NpcId target_=0,queued_=0,last_punch_target_=0;
    unsigned remaining_=0,cooldown_=0,combo_=0,combo_left_=0;
    float strength_=0;std::uint64_t sequence_=0;
    KickParameters active_kick_{};
    void reset_cycle() noexcept {kind_=StrikeKind::none;phase_=StrikePhase::idle;target_=0;remaining_=0;strength_=0;}
    bool start(StrikeKind kind,NpcId target,float strength) noexcept {
        if(!target||cooldown_||sequence_==std::numeric_limits<std::uint64_t>::max())return false;
        kind_=kind;target_=target;strength_=std::clamp(strength,0.0F,1.0F);phase_=StrikePhase::windup;
        if(kind==StrikeKind::punch){
            combo_=(combo_left_&&last_punch_target_==target)?(combo_%3)+1:1;
            last_punch_target_=target;combo_left_=p_.combo_window_ticks;
            remaining_=p_.punch_windup;cooldown_=p_.punch_cooldown;
        }else{combo_=0;last_punch_target_=0;combo_left_=0;active_kick_=strength_>=0.4F?p_.kick:p_.tap;remaining_=active_kick_.windup_ticks;cooldown_=active_kick_.cycle_cooldown;}
        return true;
    }
    static bool actual_overlap(NpcId target,const NpcOverlaps& overlaps) noexcept {
        bool seen=false;
        for(const auto& c:overlaps)if(c.id==target){if(!c.overlapping||!c.accepts_reaction)return false;seen=true;}
        return seen;
    }
public:
    explicit CartoonStrikes(StrikeParameters p={}) : p_(p) {if(!valid(p_))throw std::invalid_argument("invalid contextual arcade tuning");}
    StrikeIntent step(bool ready,NpcId focus,bool punch,std::optional<float> released_charge,const NpcOverlaps& overlaps) noexcept {
        if(cooldown_>0)--cooldown_;
        if(combo_left_>0)--combo_left_;
        if(!ready||!focus||(target_&&target_!=focus)){
            reset_cycle();queued_=0;combo_=combo_left_=0;last_punch_target_=0;return {};
        }
        if(queued_&&queued_!=focus)queued_=0;
        if(phase_==StrikePhase::idle){
            if(released_charge&&std::isfinite(*released_charge)&&start(StrikeKind::kick,focus,*released_charge))queued_=0;
            else if((punch||queued_==focus)&&start(StrikeKind::punch,focus,0.25F))queued_=0;
        }else if(phase_==StrikePhase::windup){
            if(--remaining_==0){
                phase_=StrikePhase::accent;++sequence_;
                StrikeIntent out{kind_,phase_,target_,true,strength_,combo_,std::nullopt};
                if(actual_overlap(target_,overlaps)){
                    const auto style=kind_==StrikeKind::punch?ReactionStyle::punch_stagger:
                        strength_>=0.4F?ReactionStyle::kick_comic_recoil:ReactionStyle::kick_soft;
                    out.reaction=ReactionEvent{sequence_,target_,style,strength_,combo_};
                }
                return out;
            }
        }else if(phase_==StrikePhase::accent){phase_=StrikePhase::recovery;remaining_=kind_==StrikeKind::punch?p_.punch_recovery:active_kick_.recovery_ticks;}
        else{if(punch&&kind_==StrikeKind::punch)queued_=focus;if(--remaining_==0)reset_cycle();}
        return {kind_,phase_,target_,phase_!=StrikePhase::idle,strength_,combo_,std::nullopt};
    }
    void discard_queued() noexcept {queued_=0;}
    void cancel() noexcept {reset_cycle();queued_=0;combo_=combo_left_=0;last_punch_target_=0;}
    bool can_start() const noexcept {return phase_==StrikePhase::idle&&cooldown_==0;}
};

enum class ContextHint : std::uint8_t { unavailable, on_foot, focusing_no_target, focusing_target, charging, striking, vehicle };
struct ContextIntent {
    MovementIntent movement{};FocusIntent focus{};StrikeIntent strike{};
    ContextHint hint=ContextHint::unavailable;bool charging=false,strike_actions_available=false,vehicle_entry_available=false;float charge_fraction=0;
};
class ContextSession {
    Locomotion locomotion_;
    StrikeParameters tuning_;
    FocusTracker focus_;
    CartoonStrikes strikes_;
    bool charging_=false;
    NpcId charge_target_=0;
    unsigned charge_=0;
    void cancel_charge() noexcept {charging_=false;charge_target_=0;charge_=0;}
public:
    explicit ContextSession(Parameters p={},StrikeParameters tuning={}) : locomotion_(p),tuning_(tuning),strikes_(tuning) {}
    void cancel_input() noexcept {cancel_charge();focus_.cancel_until_release();strikes_.cancel();locomotion_.suspend();}
    ContextIntent step(ContextActions input,const CharacterObservation& observed,Planar view_direction,
                       const FocusCandidates& candidates,const NpcOverlaps& overlaps={}) noexcept {
        ContextIntent out{};InputFrame motion=input.movement;
        const bool context_ready=input.active&&motion.focused&&usable(observed)&&!observed.attached&&!input.device_lost;
        if(!context_ready&&input.focus_held)focus_.cancel_until_release();
        if(input.device_lost)focus_.cancel_until_release();
        out.focus=focus_.step(input.focus_held,context_ready,view_direction,candidates);
        const bool target_ready=context_ready&&out.focus.target&&settled(observed)&&!motion.interact_pressed;
        if(!target_ready||(charging_&&charge_target_!=out.focus.target))cancel_charge();
        // A on foot and outside active aim is the ordinary hop; contextual
        // aim takes precedence and cannot emit both hop and comic kick.
        motion.hop_pressed=motion.hop_pressed||(!input.focus_held&&context_ready&&input.a_pressed);
        if(input.focus_held)motion.hop_pressed=false;
        std::optional<float> release;
        if(target_ready&&input.a_pressed&&strikes_.can_start()&&!charging_){strikes_.discard_queued();charging_=true;charge_target_=out.focus.target;charge_=0;}
        if(charging_){
            if(input.a_released){release=static_cast<float>(charge_)/static_cast<float>(tuning_.charge_ticks);cancel_charge();}
            else if(input.a_held){if(charge_<tuning_.charge_ticks)++charge_;}
            else cancel_charge(); // missing/unresponsive input, never synthesize release
        }
        out.strike=strikes_.step(target_ready,out.focus.target,input.b_pressed&&!input.a_pressed&&!charging_&&!release,release,overlaps);
        out.charging=charging_;out.strike_actions_available=target_ready&&!charging_&&strikes_.can_start();out.charge_fraction=charging_?static_cast<float>(charge_)/static_cast<float>(tuning_.charge_ticks):0;
        if(charging_||out.strike.lock_motion){
            motion.move={};motion.tail_brace=charging_||out.strike.kind==StrikeKind::kick;
            motion.hop_pressed=false;motion.interact_pressed=false;
        }
        if(!input.active||input.device_lost){motion.focused=false;motion.hop_pressed=motion.interact_pressed=motion.camera_pressed=false;}
        out.vehicle_entry_available=context_ready&&!input.focus_held&&!charging_&&!out.strike.lock_motion&&settled(observed)&&
            observed.vehicle_candidate&&magnitude(limited(observed.measured_velocity,locomotion_.parameters().sprint_speed))<=locomotion_.parameters().enter_max_speed;
        out.movement=locomotion_.step(motion,observed);
        if(out.movement.mount!=MountIntent::none)out.vehicle_entry_available=false;
        if(charging_)out.movement.cue=MotionCue::kick_charge;
        else if(out.strike.phase!=StrikePhase::idle){
            const bool box=out.strike.kind==StrikeKind::punch;
            if(out.strike.phase==StrikePhase::windup)out.movement.cue=box?MotionCue::box_windup:MotionCue::kick_windup;
            else if(out.strike.phase==StrikePhase::accent)out.movement.cue=box?MotionCue::box_accent:MotionCue::kick_accent;
            else if(out.strike.phase==StrikePhase::recovery)out.movement.cue=box?MotionCue::box_recover:MotionCue::kick_recover;
        }
        if(!usable(observed)||!input.active||!motion.focused)out.hint=ContextHint::unavailable;
        else if(observed.attached)out.hint=ContextHint::vehicle;
        else if(out.charging)out.hint=ContextHint::charging;
        else if(out.strike.lock_motion)out.hint=ContextHint::striking;
        else if(out.focus.held)out.hint=out.focus.target?ContextHint::focusing_target:ContextHint::focusing_no_target;
        else out.hint=ContextHint::on_foot;
        return out;
    }
};

// One device snapshot per tick from an authorized native game-input adapter.
// Mapping implemented here is in semantic Xbox button terms, not an invented
// SDK enum. The existing desktop native provider must supply actual samples.
// Semantic native edge bits match VICE's gamepad-v1 wire positions. The
// separately compiled SDK witness asserts each position against the real enum.
enum class PadEdge : std::uint32_t {
    a=1U<<0U,b=1U<<1U,x=1U<<2U,y=1U<<3U,lights=1U<<6U,radio=1U<<8U,view=1U<<10U,
    l3=1U<<12U,r3=1U<<13U
};
inline constexpr std::uint32_t pad_edge(PadEdge b) noexcept{return static_cast<std::uint32_t>(b);}
struct PadSample {
    bool connected=false,a=false,b=false,y=false,view=false,radio_hold=false,radio_off=false;
    float lt=0,rt=0;Planar move{},look{};
    // Only a verified provider may advertise the actual west-button field.
    bool use_x_available=false,use_x_held=false;
    bool handbrake=false,look_back=false;
    // Optional real accepted-update edge accumulation from the shared VICE
    // provider. Legacy verified held-only providers retain old behavior.
    bool observed_edges=false,observed_neutral=false;
    std::uint32_t observed_buttons=0,pressed=0,released=0;
};
struct PadIntent {
    ContextActions actions{};bool pad_ready=false,radio_open=false,radio_cancel=false,radio_confirm=false,radio_off=false,radio_owns_input=false;
    float throttle=0,steering=0,brake=0;Planar look{};
    bool use_x_available=false,use_x_held=false,shared_native=false,toggle_lamps=false,handbrake=false,look_back=false;
};
struct ControllerDrive {float throttle=0,steering=0,brake=1;};
inline ControllerDrive controller_drive(const PadIntent& p,float forward_speed) noexcept {
    if(!std::isfinite(forward_speed)||!std::isfinite(p.throttle)||!std::isfinite(p.steering)||!std::isfinite(p.brake))return {};
    ControllerDrive out{p.throttle,p.steering,p.brake};
    // Shared normal controller: LT brakes forward travel; with RT released,
    // near standstill or already reversing, LT requests signed reverse.
    // Preserve old explicit provider recipe and authoritative physics.
    if(p.shared_native&&p.throttle<=0.045F&&p.brake>0.10F&&forward_speed<=0.30F){out.throttle=-p.brake;out.brake=0;}
    return out;
}
class PadRouter {
    PadSample previous_{};bool ready_=false,aim_=false,radio_=false,radio_suppressed_=false;
    bool explicit_controller_pace_=false;
    shared_walk::RepeatedPressPace pace_{};
    static bool neutral(PadSample p) noexcept {
        if(p.observed_edges)return p.observed_neutral&&!p.observed_buttons&&!p.pressed&&!p.released;
        return !p.a&&!p.b&&!p.y&&!p.view&&!p.radio_hold&&!p.radio_off&&(!p.use_x_available||!p.use_x_held)&&std::isfinite(p.lt)&&std::isfinite(p.rt)&&p.lt>=0&&p.rt>=0&&p.lt<0.1F&&p.rt<0.1F&&
               finite(p.move)&&finite(p.look)&&magnitude(p.move)<0.15F&&magnitude(p.look)<0.15F;
    }
public:
    explicit PadRouter(bool explicit_pace=false) noexcept : explicit_controller_pace_(explicit_pace) {}
    PadIntent step(PadSample p,bool window_focused,bool attached,bool active) noexcept {
        PadIntent out{};out.actions.active=active;out.actions.movement.focused=window_focused;
        if(!p.connected||!window_focused||!active||!std::isfinite(p.lt)||!std::isfinite(p.rt)||!finite(p.move)||!finite(p.look)){
            out.actions.device_lost=ready_;ready_=false;aim_=radio_=radio_suppressed_=false;previous_={};pace_.reset();return out;
        }
        if(!ready_){if(neutral(p)){ready_=true;previous_=p;}return out;}
        out.pad_ready=true;out.shared_native=p.observed_edges;out.look=limited(p.look,1);out.handbrake=p.handbrake;out.look_back=p.look_back;auto& actions=out.actions;
        const auto press=[&](PadEdge b,bool held,bool before){return p.observed_edges?(p.pressed&pad_edge(b))!=0:held&&!before;};
        const auto release=[&](PadEdge b,bool held,bool before){return p.observed_edges?(p.released&pad_edge(b))!=0:!held&&before;};
        actions.movement.move=limited(p.move,1);actions.movement.interact_pressed=press(PadEdge::y,p.y,previous_.y);
        actions.movement.camera_pressed=press(PadEdge::view,p.view,previous_.view);
        if(!attached){
            radio_=radio_suppressed_=false;
            out.use_x_available=p.use_x_available;out.use_x_held=p.use_x_available&&(p.use_x_held||press(PadEdge::x,p.use_x_held,previous_.use_x_held));
            aim_=aim_?p.lt>0.15F:p.lt>=0.25F;
            actions.focus_held=aim_;actions.a_held=p.a;actions.a_pressed=press(PadEdge::a,p.a,previous_.a);
            actions.a_released=release(PadEdge::a,p.a,previous_.a);actions.b_pressed=press(PadEdge::b,p.b,previous_.b);
            actions.movement.analog_control=true;
            if(explicit_controller_pace_){
                const bool pace_ok=!aim_&&!p.b&&!(p.rt>0.5F);
                const auto pace=pace_.step({p.a,actions.a_pressed,actions.a_released},pace_ok,magnitude(actions.movement.move)>0.07F);
                actions.movement.explicit_pace=true;
                actions.movement.jog=pace_ok&&pace==shared_walk::FootPace::jog;
                actions.movement.sprint=pace_ok&&pace==shared_walk::FootPace::sprint;
            }else{
                actions.movement.sprint=p.rt>0.5F;
            }
        }else{
            aim_=false;out.throttle=std::clamp(p.rt,0.0F,1.0F);out.steering=std::clamp(p.move.x,-1.0F,1.0F);out.brake=std::clamp(p.lt,0.0F,1.0F);
            if(!p.radio_hold&&!radio_)radio_suppressed_=false;
            // A complete radio click between accepted updates has no
            // observed selector interval or hover: never commit from it.
            if(p.radio_hold&&!radio_&&!radio_suppressed_&&
               (!p.observed_edges||press(PadEdge::radio,p.radio_hold,previous_.radio_hold))){
                radio_=true;out.radio_open=true;
            }
            out.radio_off=press(PadEdge::x,p.radio_off,previous_.radio_off);
            out.toggle_lamps=p.observed_edges&&!radio_&&!p.radio_hold&&(p.pressed&pad_edge(PadEdge::lights));
            if(radio_){
                out.radio_owns_input=true;
                // Radio selection owns these face-button edges while mounted;
                // no boxing/kick/hop or camera/vehicle transition from them.
                out.radio_cancel=press(PadEdge::b,p.b,previous_.b);
                out.radio_confirm=release(PadEdge::radio,p.radio_hold,previous_.radio_hold)&&!out.radio_cancel;
                actions.movement.interact_pressed=actions.movement.camera_pressed=false;
                if(out.radio_cancel){radio_=false;radio_suppressed_=true;}
                else if(out.radio_confirm||!p.radio_hold)radio_=false;
            }
        }
        previous_=p;return out;
    }
};
} // namespace palmetto
