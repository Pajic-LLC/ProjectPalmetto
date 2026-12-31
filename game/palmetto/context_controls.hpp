#pragma once
#include "arcade_reactions.hpp"
#if defined(__has_include) && __has_include(<vice/runtime/standard_gameplay_controls.hpp>)
#include <vice/runtime/standard_gameplay_controls.hpp>
#include "locomotion.hpp"
#else
#include "locomotion.hpp"
#endif
#if !(defined(__has_include) && __has_include(<vice/runtime/standard_gameplay_controls.hpp>))
namespace vice::runtime::module::gameplay {
inline float shape_trigger(float x) noexcept {return std::isfinite(x)?std::clamp((x-.045F)/.955F,0.F,1.F):0.F;}
}
#endif
#if defined(__has_include) && __has_include(<vice/runtime/explicit_foot_pace.hpp>)
#include <vice/runtime/explicit_foot_pace.hpp>
#else
namespace palmetto::shared_walk {
enum class FootPace : std::uint8_t { walk, jog, sprint };
struct PaceButton { bool held=false, pressed=false, released=false; };
class RepeatedPressPace {
    static constexpr unsigned tap_hold_limit=36, tap_gap_limit=48, sprint_timeout=54;
    unsigned held_ticks_=0, age_since_tap_=tap_gap_limit+1, sprint_left_=0;
    bool press_admitted_=false, previous_held_=false;
public:
    void reset() noexcept { held_ticks_=0; age_since_tap_=tap_gap_limit+1; sprint_left_=0; press_admitted_=false; previous_held_=false; }
    FootPace step(PaceButton in,bool eligible,bool moving) noexcept {
        if(!eligible){reset();return FootPace::walk;}
        if(sprint_left_)--sprint_left_;
        if(!moving){ age_since_tap_=tap_gap_limit+1; sprint_left_=0; }
        if(in.pressed){
            press_admitted_=moving;
            if(moving&&age_since_tap_<=tap_gap_limit)sprint_left_=sprint_timeout;
            held_ticks_=0; age_since_tap_=0;
        } else if(in.held) { if(held_ticks_<1000)++held_ticks_; if(age_since_tap_<1000)++age_since_tap_; }
        if(in.released){ if(press_admitted_&&held_ticks_<=tap_hold_limit) age_since_tap_=0; press_admitted_=false; held_ticks_=0; }
        previous_held_=in.held;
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
    bool free_kick_held=false; // separate on-foot RT action, never vehicle or radio
    bool pouch_pressed=false;
    bool cancel_combat=false; // explicit modal/actor ownership loss, not LT release
};
struct FocusCandidate {NpcId id=0;Planar relative{};bool eligible=false,visible=false;};
using FocusCandidates=std::array<FocusCandidate,8>;
// Fictional proximity controls, separate from the old isolated art marker.
// These distances are virtual gameplay tolerances, not physical contact models.
inline constexpr float arcade_select_radius=3.2F,arcade_keep_radius=4.0F,arcade_contact_radius=1.40F,arcade_vertical=0.60F;
inline constexpr NpcId whiff_target=std::numeric_limits<NpcId>::max();
inline bool arcade_candidate(const FocusCandidate& c,float radius) noexcept {
    return c.id&&c.id!=whiff_target&&c.eligible&&c.visible&&finite(c.relative)&&
        magnitude(c.relative)>.001F&&magnitude(c.relative)<=radius;
}
struct FocusIntent {bool held=false;NpcId target=0;Planar relative{};};
class FocusTracker {
    NpcId target_=0;bool wait_release_=false;bool arcade_=false;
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
    explicit FocusTracker(bool arcade=false) noexcept:arcade_(arcade){}
    void cancel_until_release() noexcept {target_=0;wait_release_=true;}
    FocusIntent step(bool held,bool ready,Planar forward,const FocusCandidates& candidates) noexcept {
        if(!held){target_=0;wait_release_=false;return {};}
        if(!ready){cancel_until_release();return {true,0,{}};}
        if(wait_release_)return {true,0,{}};
        if(target_){
            for(const auto& c:candidates)if(c.id==target_&&unique(candidates,c.id)&&(arcade_?arcade_candidate(c,arcade_keep_radius):eligible(c,forward)))return {true,target_,c.relative};
            cancel_until_release();return {true,0,{}};
        }
        float best=std::numeric_limits<float>::infinity();Planar relative{};
        for(const auto& c:candidates){
            if(!unique(candidates,c.id))continue;
            const float dist=magnitude(c.relative);
            float score=dist;
            if(arcade_){
                if(!arcade_candidate(c,arcade_select_radius)||!finite(forward))continue;
                const float fm=magnitude(forward);
                if(fm<.001F)continue;
                const float alignment=(c.relative.x*forward.x+c.relative.z*forward.z)/(dist*fm);
                // Close bystanders require no exact crosshair; distant candidates
                // must be on the broadly visible camera side. Once selected, a
                // camera turn does not change target ownership.
                if(dist>1.45F&&alignment<0.F)continue;
                score=dist+.45F*(1.F-alignment);
            }else if(!eligible(c,forward))continue;
            if(score<best||(score==best&&c.id<target_)){target_=c.id;best=score;relative=c.relative;}
        }
        return {true,target_,relative};
    }
};

enum class StrikeKind : std::uint8_t { none, punch, kick };
// Full-world opt-in pre-strike geometry, independently separate from actual
// per-accent visual overlap. Index 0=Box, 1=tap, 2=charged tail kick.
struct StrikeAlignment {
    NpcId id=0;
    bool valid=false;
    std::array<float,3> preferred_distance{.64F,.78F,.67F};
    std::array<bool,3> aligned{};
};
using StrikeAlignments=std::array<StrikeAlignment,8>;
inline unsigned strike_variant(StrikeKind kind,float strength)noexcept{
    return kind==StrikeKind::punch?0U:strength>=.4F?2U:1U;
}
struct AccentRequest {NpcId target=0;StrikeKind kind=StrikeKind::none;float strength=0;};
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
        if(!target||target==whiff_target)return false;
        unsigned seen=0;
        for(const auto& c:overlaps)if(c.id==target){if(!c.overlapping||!c.accepts_reaction)return false;++seen;}
        return seen==1;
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
    bool active() const noexcept {return phase_!=StrikePhase::idle;}
    bool whiffing() const noexcept {return active()&&target_==whiff_target;}
    NpcId committed_target()const noexcept{return active()?target_:0;}
    [[nodiscard]] bool recovering()const noexcept{return phase_==StrikePhase::accent||phase_==StrikePhase::recovery;}
    [[nodiscard]] AccentRequest accent_next()const noexcept{
        if(phase_!=StrikePhase::windup||remaining_!=1||target_==whiff_target)return {};
        return {target_,kind_,strength_};
    }
};

enum class ContextHint : std::uint8_t { unavailable, on_foot, focusing_no_target, focusing_target, charging, striking, vehicle };
struct ContextIntent {
    MovementIntent movement{};FocusIntent focus{};StrikeIntent strike{};
    ContextHint hint=ContextHint::unavailable;bool charging=false,strike_actions_available=false,vehicle_entry_available=false;float charge_fraction=0;
    bool approaching=false; // owned short solver step, not a teleport or reaction
    NpcId body_target=0;Planar body_relative{}; // committed actor, independent of physical LT
};
class ContextSession {
    Locomotion locomotion_;
    StrikeParameters tuning_;
    FocusTracker focus_;
    CartoonStrikes strikes_;
    bool charging_=false;
    NpcId charge_target_=0;
    unsigned charge_=0;
    bool arcade_=false,visual_contact_=false;
    NpcId free_target_=0,pending_target_=0;
    StrikeKind pending_kind_=StrikeKind::none;
    unsigned pending_ticks_=0,pending_charge_=0;
    bool pending_release_=false;
    void clear_pending() noexcept {pending_kind_=StrikeKind::none;pending_target_=0;pending_ticks_=pending_charge_=0;pending_release_=false;}
    static std::optional<Planar> current_target(NpcId id,const FocusCandidates& c) noexcept {
        if(!id||id==whiff_target)return std::nullopt;
        std::optional<Planar> found;unsigned matches=0;
        for(const auto& e:c)if(e.id==id){++matches;if(arcade_candidate(e,arcade_keep_radius))found=e.relative;}
        return matches==1?found:std::nullopt;
    }
    static bool contact(NpcId id,const NpcOverlaps& hits) noexcept {
        return id&&id!=whiff_target&&std::count_if(hits.begin(),hits.end(),[&](const auto& h){return h.id==id;})==1&&
            std::any_of(hits.begin(),hits.end(),[&](const auto& h){return h.id==id&&h.overlapping&&h.accepts_reaction;});
    }
    static NpcId free_pick(const FocusCandidates& candidates,const NpcOverlaps& hits,bool visual) noexcept {
        NpcId result=whiff_target;float best=std::numeric_limits<float>::infinity();
        for(const auto& c:candidates){
            if(!arcade_candidate(c,visual?2.4F:arcade_contact_radius)||(!visual&&!contact(c.id,hits))||
               std::count_if(candidates.begin(),candidates.end(),[&](const auto& other){return other.id==c.id;})!=1)continue;
            const auto dist=magnitude(c.relative);
            if(dist<best||(dist==best&&c.id<result)){result=c.id;best=dist;}
        }
        return result;
    }
    static const StrikeAlignment* alignment(NpcId id,const StrikeAlignments& values)noexcept{
        if(!id||id==whiff_target)return nullptr;
        const StrikeAlignment* found=nullptr;
        for(const auto& x:values)if(x.id==id){if(found)return nullptr;found=&x;}
        return found&&found->valid?found:nullptr;
    }
    bool prepared(NpcId id,StrikeKind kind,float strength,const StrikeAlignments& values,const NpcOverlaps& overlaps,const CharacterObservation& observed)const noexcept{
        if(!visual_contact_)return contact(id,overlaps);
        const auto* a=alignment(id,values);
        return a&&a->aligned[strike_variant(kind,strength)]&&magnitude(observed.measured_velocity)<=.30F;
    }
    static void close_gap(InputFrame& motion,Planar relative,const StrikeAlignment* a,unsigned variant,bool geometric_ready)noexcept{
        const float distance=magnitude(relative);
        const float preferred=a?a->preferred_distance[variant]:0.F;
        const float gap=distance-preferred;
        // Solver-driven approach only. Do not animation-lunge, teleport, or
        // enter a windup while closing. Brake using the existing controller
        // near the admitted contact footprint, then wait for measured speed.
        const bool usable_gap=a&&std::isfinite(preferred)&&preferred>=.56F&&preferred<=1.05F&&distance>.001F;
        float amount=0;
        if(usable_gap&&!geometric_ready&&std::abs(gap)>.018F)
            amount=std::copysign(std::clamp(std::abs(gap)*2.6F,.035F,1.F),gap);
        motion.move=distance>.001F?Planar{relative.x/distance*amount,relative.z/distance*amount}:Planar{};
        motion.analog_control=true;motion.explicit_pace=true;
        motion.sprint=amount>0&&gap>1.05F;motion.jog=amount>0&&gap>.38F;
        motion.hop_pressed=motion.interact_pressed=false;motion.tail_brace=false;
    }
    void cancel_charge() noexcept {charging_=false;charge_target_=0;charge_=0;}
    bool pending_committed()const noexcept {return pending_kind_==StrikeKind::punch||(pending_kind_==StrikeKind::kick&&pending_release_);}
    void cancel_combat_state() noexcept {cancel_charge();clear_pending();free_target_=0;focus_.cancel_until_release();strikes_.cancel();}
public:
    explicit ContextSession(Parameters p={},StrikeParameters tuning={},bool arcade=false,bool visible_contact=false) : locomotion_(p),tuning_(tuning),focus_(arcade),strikes_(tuning),arcade_(arcade),visual_contact_(arcade&&visible_contact) {}
    void cancel_input() noexcept {cancel_combat_state();locomotion_.suspend();}
    bool committed_action()const noexcept{return arcade_&&(strikes_.active()||pending_committed()||(visual_contact_&&pending_kind_!=StrikeKind::none));}
    AccentRequest accent_next()const noexcept{return visual_contact_?strikes_.accent_next():AccentRequest{};}
    ContextIntent step(ContextActions input,const CharacterObservation& observed,Planar view_direction,
                       const FocusCandidates& candidates,const NpcOverlaps& overlaps={},const StrikeAlignments& alignment_values={}) noexcept {
        ContextIntent out{};InputFrame motion=input.movement;
        if(arcade_&&input.cancel_combat){cancel_combat_state();
            input.focus_held=input.free_kick_held=input.a_held=input.a_pressed=input.a_released=input.b_pressed=false;
        }
        const bool context_ready=input.active&&motion.focused&&usable(observed)&&!observed.attached&&!input.device_lost;
        if(!context_ready&&input.focus_held)focus_.cancel_until_release();
        if(input.device_lost)focus_.cancel_until_release();
        out.focus=focus_.step(input.focus_held,context_ready,view_direction,candidates);
        const bool on_ground=context_ready&&settled(observed)&&!motion.interact_pressed;
        NpcId action_target=out.focus.target;
        if(arcade_&&!input.focus_held){
            // Free B or RT+A always animates, even when aimed into empty space.
            // Sample contact only on the triggering edge and never retarget a
            // windup, a charged release, or its recovery based on camera motion.
            if(!charging_&&!strikes_.active()&&(!visual_contact_||pending_kind_==StrikeKind::none))free_target_=0;
            if(on_ground&&!free_target_&&(input.b_pressed||(input.free_kick_held&&input.a_pressed)))
                free_target_=free_pick(candidates,overlaps,visual_contact_);
            if(free_target_&&free_target_!=whiff_target&&
               std::none_of(candidates.begin(),candidates.end(),[&](const auto& c){return c.id==free_target_&&arcade_candidate(c,arcade_keep_radius);})) {
                // An actual target vanished. Do not redirect the event to
                // another character or synthesize a hit after cancellation.
                free_target_=0;
            }
            action_target=free_target_;
            input.a_pressed=input.a_pressed&&input.free_kick_held;
            input.a_held=input.a_held&&input.free_kick_held;
            input.a_released=input.a_released&&input.free_kick_held;
        }else if(input.focus_held&&(!visual_contact_||(pending_kind_==StrikeKind::none&&!charging_)))free_target_=0;
        // Focus mode without a nearby NPC remains a manual animated whiff.
        // An invalidated prior lock is not an invitation to change targets.
        if(arcade_&&input.focus_held&&on_ground&&!action_target&&!charging_&&!strikes_.active()&&pending_kind_==StrikeKind::none&&
           (input.b_pressed||input.a_pressed)){
            if(visual_contact_){free_target_=free_pick(candidates,overlaps,true);action_target=free_target_;}
            else action_target=whiff_target;
        }
        if(visual_contact_&&charging_&&charge_target_&&charge_target_!=whiff_target&&
           (input.focus_held||input.free_kick_held)&&current_target(charge_target_,candidates))action_target=charge_target_;
        if(arcade_&&input.focus_held&&!out.focus.target&&(charge_target_==whiff_target||strikes_.whiffing()))action_target=whiff_target;
        // A pressed B or actually released A commits a single animation
        // cycle. Letting go of the aim modifier is not device/window/modal
        // loss and must not cancel an already committed punch in windup.
        // Keep the originally selected entity, or the original air-whiff,
        // regardless of a subsequent focus acquisition or camera orbit.
        if(arcade_&&strikes_.active()){
            const auto committed=strikes_.committed_target();
            if(committed==whiff_target||current_target(committed,candidates)||(visual_contact_&&strikes_.recovering())){
                action_target=committed;
                if(input.focus_held&&out.focus.target!=committed)input.b_pressed=false;
                input.a_pressed=false; // no new charge before this cycle is done
            }else action_target=0; // lost identity/visibility/region, never redirect
        }
        if(arcade_&&pending_kind_!=StrikeKind::none&&pending_committed()){
            action_target=current_target(pending_target_,candidates)?pending_target_:0;
        }
        bool target_ready=on_ground&&action_target;
        if(!target_ready||(charging_&&charge_target_!=action_target))cancel_charge();
        if(input.focus_held||(input.free_kick_held&&(charging_||input.a_pressed||input.a_held)))motion.hop_pressed=false;
        // A focus-selected actor can be a little farther away or not yet
        // facing the player. Queue the *single original button edge*, take
        // a brief ordinary solver-driven step, and recheck contact every tick.
        // Never pull toward the target merely because LT is held.
        if(arcade_&&pending_kind_!=StrikeKind::none){
            const auto relative=current_target(pending_target_,candidates);
            const bool away=relative&&finite(motion.move)&&magnitude(motion.move)>.45F&&
                (motion.move.x*relative->x+motion.move.z*relative->z)<0;
            // A queued B approach is committed by the original press; an A
            // approach only becomes committed once the actual A release is
            // observed. Releasing aim while still holding A cancels charge.
            const bool valid_pending=on_ground&&relative&&
                (pending_committed()||(input.focus_held&&pending_target_==out.focus.target)||
                 (visual_contact_&&(input.free_kick_held||input.focus_held)&&pending_target_==free_target_))&&!away&&pending_ticks_<(visual_contact_?240U:120U);
            if(!valid_pending){clear_pending();action_target=0;target_ready=false;}
            else{action_target=pending_target_;target_ready=true;}
        }
        if(arcade_&&target_ready&&pending_kind_==StrikeKind::none&&
           (visual_contact_?action_target!=whiff_target:(input.focus_held&&out.focus.target&&!contact(action_target,overlaps)))&&
           !charging_&&strikes_.can_start()&&(input.a_pressed||input.b_pressed)){
            pending_target_=action_target;pending_kind_=input.a_pressed?StrikeKind::kick:StrikeKind::punch;
            pending_ticks_=pending_charge_=0;pending_release_=false;
        }
        std::optional<float> release;
        if(pending_kind_!=StrikeKind::none){
            ++pending_ticks_;
            if(pending_kind_==StrikeKind::kick){
                if(input.a_released)pending_release_=true;
                else if(!pending_release_&&input.a_held&&pending_charge_<tuning_.charge_ticks)++pending_charge_;
                else if(!pending_release_&&!input.a_held){clear_pending();}
            }
            const float desired_strength=pending_kind_==StrikeKind::kick
                ?(pending_release_?float(pending_charge_)/tuning_.charge_ticks:1.F):.25F;
            if(pending_kind_!=StrikeKind::none&&prepared(pending_target_,pending_kind_,desired_strength,alignment_values,overlaps,observed)){
                if(pending_kind_==StrikeKind::punch)input.b_pressed=true;
                else if(pending_release_){release=static_cast<float>(pending_charge_)/tuning_.charge_ticks;input.a_pressed=false;}
                else{charging_=true;charge_target_=pending_target_;charge_=pending_charge_;input.a_pressed=false;}
                clear_pending();
            }else if(pending_kind_!=StrikeKind::none){
                const auto relative=current_target(pending_target_,candidates).value_or(Planar{});
                const float distance=magnitude(relative);
                if(visual_contact_){
                    const auto* a=alignment(pending_target_,alignment_values);
                    const auto variant=strike_variant(pending_kind_,desired_strength);
                    close_gap(motion,relative,a,variant,a&&a->aligned[variant]);
                }else{
                    const float amount=std::clamp((distance-1.12F)*1.5F,0.F,0.95F);
                    motion.move=distance>.001F?Planar{relative.x/distance*amount,relative.z/distance*amount}:Planar{};
                    motion.analog_control=true;motion.sprint=motion.jog=false;motion.hop_pressed=motion.interact_pressed=false;
                }
                out.approaching=true;input.b_pressed=input.a_pressed=false;
            }
        }
        if(target_ready&&input.a_pressed&&strikes_.can_start()&&!charging_){strikes_.discard_queued();charging_=true;charge_target_=action_target;charge_=0;}
        if(charging_){
            if(input.a_released){
                const auto strength=static_cast<float>(charge_)/static_cast<float>(tuning_.charge_ticks);
                if(visual_contact_&&charge_target_!=whiff_target&&!prepared(charge_target_,StrikeKind::kick,strength,alignment_values,overlaps,observed)){
                    pending_target_=charge_target_;pending_kind_=StrikeKind::kick;pending_ticks_=0;
                    pending_charge_=charge_;pending_release_=true;const auto* a=alignment(pending_target_,alignment_values);
                    const auto variant=strike_variant(StrikeKind::kick,strength);
                    close_gap(motion,current_target(pending_target_,candidates).value_or(Planar{}),a,variant,a&&a->aligned[variant]);out.approaching=true;
                }else release=strength;
                cancel_charge();
            }
            else if(input.a_held){if(charge_<tuning_.charge_ticks)++charge_;}
            else cancel_charge(); // missing/unresponsive input, never synthesize release
        }
        out.strike=strikes_.step(target_ready&&!out.approaching,action_target,input.b_pressed&&!input.a_pressed&&!charging_&&!release&&(!visual_contact_||strikes_.can_start()),release,overlaps);
        if(out.strike.target==whiff_target)out.strike.target=0;
        // The actual avatar body and ambient reservation follow the
        // committed target even if aim is no longer held. Focus UI itself
        // stays a true report of the physical modifier and its selection.
        if(arcade_){
            const auto chosen=(out.strike.lock_motion||charging_||out.approaching)?action_target:out.focus.target;
            if(const auto relative=current_target(chosen,candidates)){
                out.body_target=chosen;out.body_relative=*relative;
                if(visual_contact_&&input.focus_held&&(out.strike.lock_motion||charging_||out.approaching))out.focus={true,chosen,*relative};
            }
        }
        out.charging=charging_;out.strike_actions_available=target_ready&&!out.approaching&&!charging_&&strikes_.can_start();out.charge_fraction=charging_?static_cast<float>(charge_)/static_cast<float>(tuning_.charge_ticks):0;
        if(charging_||out.strike.lock_motion){
            motion.move={};motion.tail_brace=charging_||out.strike.kind==StrikeKind::kick;
            motion.hop_pressed=false;motion.interact_pressed=false;
        }
        if(!input.active||input.device_lost){motion.focused=false;motion.hop_pressed=motion.interact_pressed=motion.camera_pressed=false;}
        out.vehicle_entry_available=context_ready&&!input.focus_held&&!input.free_kick_held&&!charging_&&!out.strike.lock_motion&&!out.approaching&&settled(observed)&&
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
    a=1U<<0U,b=1U<<1U,x=1U<<2U,y=1U<<3U,pouch=1U<<6U,lights=1U<<6U,radio=1U<<8U,view=1U<<10U,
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
    bool observed_edges=false,observed_neutral=false;bool pouch=false;
    std::uint32_t observed_buttons=0,pressed=0,released=0;
};
struct PadIntent {
    ContextActions actions{};bool pad_ready=false,radio_open=false,radio_cancel=false,radio_confirm=false,radio_off=false,radio_owns_input=false;
    float throttle=0,steering=0,brake=0;Planar look{};
    bool use_x_available=false,use_x_held=false,shared_native=false,x_pressed=false,handbrake=false,look_back=false,physical_activity=false;
    bool lamp_pressed=false,toggle_lamps=false; // D-pad Up is pouch on foot, headlights in an admitted cabin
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
    enum class RadioInputRoute : std::uint8_t {none,cabin,personal};
    PadSample previous_{};bool ready_=false,aim_=false,radio_=false,radio_suppressed_=false;
    bool arcade_=false,free_kick_=false,a_combat_owned_=false;
    RadioInputRoute route_=RadioInputRoute::none;
    bool explicit_controller_pace_=false;
    shared_walk::RepeatedPressPace pace_{};
    template<class Actions> static bool combat_modifier(const Actions& a) noexcept {
        if constexpr(requires{a.free_kick_held;})return a.focus_held||a.free_kick_held;
        else return a.focus_held;
    }
    static bool neutral(PadSample p) noexcept {
        if(p.observed_edges)return p.observed_neutral&&!p.observed_buttons&&!p.pressed&&!p.released;
        return !p.pouch&&!p.a&&!p.b&&!p.y&&!p.view&&!p.radio_hold&&!p.radio_off&&!p.handbrake&&!p.look_back&&(!p.use_x_available||!p.use_x_held)&&std::isfinite(p.lt)&&std::isfinite(p.rt)&&p.lt>=0&&p.rt>=0&&p.lt<0.1F&&p.rt<0.1F&&
               finite(p.move)&&finite(p.look)&&magnitude(p.move)<0.15F&&magnitude(p.look)<0.15F;
    }
public:
    explicit PadRouter(bool explicit_pace=false) noexcept:explicit_controller_pace_(explicit_pace){}
    void configure_arcade(bool enabled) noexcept {arcade_=enabled;}
    PadIntent step(PadSample p,bool window_focused,bool attached,bool active,bool personal_eligible=false,bool external_modal=false,bool cabin_eligible=true) noexcept {
        // personal_eligible must be a same-update actual inventory + pair
        // projection preflight accepted by LocalSession; no input can grant it.
        const auto route=attached?(cabin_eligible?RadioInputRoute::cabin:RadioInputRoute::none):personal_eligible?RadioInputRoute::personal:RadioInputRoute::none;
        PadIntent out{};out.actions.active=active;out.actions.movement.focused=window_focused;
        if(!p.connected||!window_focused||!active||!std::isfinite(p.lt)||!std::isfinite(p.rt)||!finite(p.move)||!finite(p.look)){
            out.actions.device_lost=ready_;ready_=false;aim_=free_kick_=a_combat_owned_=radio_=radio_suppressed_=false;route_=RadioInputRoute::none;previous_={};pace_.reset();return out;
        }
        if(!ready_){if(neutral(p)){ready_=true;previous_=p;route_=route;}return out;}
        out.pad_ready=true;out.shared_native=p.observed_edges;out.look=limited(p.look,1);out.handbrake=p.handbrake;out.look_back=p.look_back;auto& actions=out.actions;
        out.physical_activity=p.pouch||p.a||p.b||p.y||p.view||p.radio_hold||p.radio_off||p.handbrake||p.look_back||p.use_x_held||p.pressed||p.released||p.observed_buttons||p.lt>.045F||p.rt>.045F||magnitude(p.move)>0||magnitude(p.look)>0;
        const auto press=[&](PadEdge b,bool held,bool before){return p.observed_edges?(p.pressed&pad_edge(b))!=0:held&&!before;};
        const auto release=[&](PadEdge b,bool held,bool before){return p.observed_edges?(p.released&pad_edge(b))!=0:!held&&before;};
        actions.movement.move=limited(p.move,1);actions.movement.analog_control=magnitude(actions.movement.move)>0;actions.movement.interact_pressed=press(PadEdge::y,p.y,previous_.y);
        actions.movement.camera_pressed=press(PadEdge::view,p.view,previous_.view);
        const bool x_press=press(PadEdge::x,p.radio_off||p.use_x_held,previous_.radio_off||previous_.use_x_held);
        out.use_x_available=!attached&&p.use_x_available;
        // Raw physical held state survives every semantic ownership change.
        out.use_x_held=p.use_x_available&&(p.use_x_held||press(PadEdge::x,p.use_x_held,previous_.use_x_held));
        if(!attached){
            out.x_pressed=x_press;actions.pouch_pressed=press(PadEdge::pouch,p.pouch,previous_.pouch);
            aim_=aim_?p.lt>0.15F:p.lt>=0.25F;
            free_kick_=arcade_&&(free_kick_?p.rt>0.15F:p.rt>=0.25F);
            const bool combat_a_context=aim_||free_kick_;
            const bool a_down=press(PadEdge::a,p.a,previous_.a),a_up=release(PadEdge::a,p.a,previous_.a);
            if(a_down&&combat_a_context)a_combat_owned_=true;
            actions.focus_held=aim_;actions.free_kick_held=free_kick_;
            actions.a_held=combat_a_context&&(!arcade_||a_combat_owned_)&&p.a;actions.a_pressed=combat_a_context&&a_down;
            actions.a_released=(arcade_?combat_a_context&&a_combat_owned_:aim_)&&a_up;
            actions.b_pressed=(aim_||arcade_)&&press(PadEdge::b,p.b,previous_.b);
            actions.movement.sprint=!combat_a_context&&(!arcade_||!a_combat_owned_)&&p.a;
            if(a_up||!p.a)a_combat_owned_=false;
        }else{
            aim_=free_kick_=false;a_combat_owned_=p.a;out.lamp_pressed=press(PadEdge::pouch,p.pouch,previous_.pouch);out.toggle_lamps=out.lamp_pressed;out.throttle=vice::runtime::module::gameplay::shape_trigger(p.rt);out.steering=std::clamp(p.move.x,-1.0F,1.0F);out.brake=vice::runtime::module::gameplay::shape_trigger(p.lt);
        }
        // Route transition/lost proof cancels instead of treating a held or
        // released button as consent for the new receiver.
        if(route_!=route){
            if(radio_){out.radio_cancel=true;out.radio_owns_input=true;}
            radio_=false;radio_suppressed_=p.radio_hold;route_=route;
        }
        if(!p.radio_hold&&!radio_)radio_suppressed_=false;
        if(route_!=RadioInputRoute::none&&!radio_&&!radio_suppressed_&&!out.radio_cancel&&
           p.radio_hold&&press(PadEdge::radio,p.radio_hold,previous_.radio_hold)){
            radio_=true;out.radio_open=true;
        }
        if(route_==RadioInputRoute::cabin&&!out.radio_cancel)
            out.radio_off=press(PadEdge::x,p.radio_off,previous_.radio_off);
        if(radio_){
            out.radio_owns_input=true;
            // Personal X is Off ONLY while the pad actually owns a wheel.
            if(route_==RadioInputRoute::personal)out.radio_off=x_press;
            out.radio_cancel=press(PadEdge::b,p.b,previous_.b);
            const bool released=release(PadEdge::radio,p.radio_hold,previous_.radio_hold);
            if(!p.radio_hold&&!released)out.radio_cancel=true;
            out.radio_confirm=released&&!out.radio_cancel;
            if(out.radio_cancel){radio_=false;radio_suppressed_=p.radio_hold;}
            else if(out.radio_confirm)radio_=false;
        }
        if(out.radio_owns_input||external_modal)out.lamp_pressed=false;
        if(out.radio_owns_input){
            actions.movement.interact_pressed=actions.movement.camera_pressed=false;
            if(!attached){
                aim_=free_kick_=false;a_combat_owned_=p.a;out.x_pressed=false;
                actions.focus_held=actions.free_kick_held=actions.a_held=actions.a_pressed=actions.a_released=actions.b_pressed=false;
                actions.movement.sprint=false;actions.movement.hop_pressed=false;actions.pouch_pressed=false;
            }
        }
        if(explicit_controller_pace_){
            const bool available=!attached&&!out.radio_owns_input&&!external_modal&&!combat_modifier(actions)&&p.lt<.25F&&p.rt<.25F;
            const auto pace=pace_.step({p.a,press(PadEdge::a,p.a,previous_.a),release(PadEdge::a,p.a,previous_.a)},available,magnitude(actions.movement.move)>.07F);
            if(!attached){
                actions.movement.explicit_pace=true;
                actions.movement.jog=available&&pace==shared_walk::FootPace::jog;
                actions.movement.sprint=available&&pace==shared_walk::FootPace::sprint;
            }
        }
        previous_=p;return out;
    }
};
} // namespace palmetto
