#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#if defined(__has_include) && __has_include(<vice/runtime/standard_gameplay_controls.hpp>)
#include <vice/runtime/standard_gameplay_controls.hpp>
namespace palmetto { namespace shared_walk = vice::runtime::module::gameplay; }
#else
namespace palmetto::shared_walk {
struct Stick { float x=0, y=0; };
inline Stick normalize_demand(Stick s) noexcept {
    if(!std::isfinite(s.x)||!std::isfinite(s.y))return {};
    const double len=std::hypot(static_cast<double>(s.x),static_cast<double>(s.y));
    if(len<=1.0)return s;
    return {static_cast<float>(s.x/len),static_cast<float>(s.y/len)};
}
inline float walk_speed(float strength,bool analog,bool sprint,bool jog) noexcept {
    if(sprint)return 4.10F;
    if(!analog)return jog?2.43F:1.28F;
    if(!std::isfinite(strength))return 0;
    return 1.28F+1.15F*std::clamp((strength-.62F)/.38F,0.F,1.F);
}
inline Stick ground_velocity_command_at_pace(Stick measured,Stick normalized_world_input,bool analog,float speed,float seconds) noexcept {
    if(!std::isfinite(measured.x)||!std::isfinite(measured.y)||!std::isfinite(seconds)||seconds<0||!std::isfinite(speed)||speed<0)return {};
    const auto m=normalize_demand(normalized_world_input);const float dt=std::min(seconds,.25F);
    const float x=m.x*speed,y=m.y*speed,dx=x-measured.x,dy=y-measured.y,d=std::hypot(dx,dy),dot=measured.x*x+measured.y*y;
    if(!std::isfinite(d))return {};
    const float demand=std::hypot(x,y);
    const float accel=(demand<.05F||!analog)?((demand<.05F||dot<0)?5.2F:3.15F):(dot<0?7.F:5.F);
    const float f=d>0?std::min(1.F,accel*dt/d):0.F;
    return {measured.x+dx*f,measured.y+dy*f};
}
inline Stick ground_velocity_command(Stick measured,Stick normalized_world_input,bool analog,bool sprint,bool jog,float seconds) noexcept {
    const auto m=normalize_demand(normalized_world_input);
    return ground_velocity_command_at_pace(measured,normalized_world_input,analog,walk_speed(std::hypot(m.x,m.y),analog,sprint,jog),seconds);
}
}
#endif

namespace palmetto {
// Game intent only: VICE owns physical state, collision, support and attachment.
// This consumes exactly one observed VICE gameplay tick, no private physics/clock.
inline constexpr float tick_seconds = 1.0F / 120.0F;
struct Planar {
    float x=0, z=0;
    friend bool operator==(const Planar&, const Planar&) = default;
};
inline bool finite(Planar v) noexcept { return std::isfinite(v.x)&&std::isfinite(v.z); }
inline float magnitude(Planar v) noexcept { return std::hypot(v.x,v.z); }
inline Planar limited(Planar v,float maximum) noexcept {
    if(!finite(v)) return {};
    // Double avoids overflow from a finite but malformed host/input value.
    const double length=std::hypot(static_cast<double>(v.x),static_cast<double>(v.z));
    if(length<=maximum) return v;
    return {static_cast<float>(static_cast<double>(v.x)*maximum/length),static_cast<float>(static_cast<double>(v.z)*maximum/length)};
}
inline Planar approach(Planar from,Planar to,float step) noexcept {
    const auto delta=limited({to.x-from.x,to.z-from.z},step);
    return {from.x+delta.x,from.z+delta.z};
}

enum class Button : std::uint8_t { hop, camera, interact, kick };
struct InputFrame {
    Planar move{}; // already world XZ, maximum length one; adapter maps camera-relative input
    bool focused=true, sprint=false, tail_brace=false;
    bool hop_pressed=false,camera_pressed=false,interact_pressed=false,kick_pressed=false;
    // Already-shaped analog demand versus digital keyboard; shared VICE owns pace/response.
    bool analog_control=false,jog=false,explicit_pace=false;
};
// Adapter feeds ordered button events, not repeat/poll counters. Preserve a tap
// pressed and released within a tick; consume each edge once; focus loss flushes.
class InputLatch {
    InputFrame frame_{};
    std::array<bool,4> held_{};
public:
    void focus(bool active) noexcept {
        // Duplicate gain announcements must not discard real current input.
        if(active==frame_.focused)return;
        frame_={};frame_.focused=active;held_.fill(false);
    }
    void movement(Planar move,bool sprint,bool brace,bool analog_control=false,bool jog=false) noexcept {
        if(!frame_.focused)return;
        frame_.move=limited(move,1);frame_.sprint=sprint;frame_.tail_brace=brace;
        frame_.analog_control=analog_control;frame_.jog=jog;
    }
    void button(Button button,bool down,bool repeat=false) noexcept {
        const auto i=static_cast<std::size_t>(button);
        if(!frame_.focused||i>=held_.size()||repeat)return;
        if(down&&!held_[i]){
            switch(button){
                case Button::hop:frame_.hop_pressed=true;break;
                case Button::camera:frame_.camera_pressed=true;break;
                case Button::interact:frame_.interact_pressed=true;break;
                case Button::kick:frame_.kick_pressed=true;break;
            }
        }
        held_[i]=down;
    }
    InputFrame consume() noexcept {
        const auto result=frame_;
        frame_.hop_pressed=frame_.camera_pressed=frame_.interact_pressed=frame_.kick_pressed=false;
        return result;
    }
};

enum class Support : std::uint8_t { walkable, steep, unsupported, airborne };
struct CharacterObservation {
    bool available=false; // both character and attachment read succeeded
    bool attached=false;  // authoritative engine attachment, never set by this layer
    bool vehicle_candidate=false; // host-selected live carrier candidate, no guessed entity ID
    Support support=Support::airborne;
    Planar measured_velocity{};
    float vertical_velocity=0, pending_jump_speed=0;
    // Optional actual world-space solver observation. No synthesized travel.
    bool actual_position_valid=false;
    double position_x=0,position_z=0;
    Planar ground_velocity{};
    std::array<std::uint8_t,16> support_id{};
};
inline bool known_support(Support s) noexcept {
    return s==Support::walkable||s==Support::steep||s==Support::unsupported||s==Support::airborne;
}
inline bool usable(const CharacterObservation& s) noexcept {
    return s.available&&known_support(s.support)&&finite(s.measured_velocity)&&
           std::isfinite(s.vertical_velocity)&&std::isfinite(s.pending_jump_speed)&&s.pending_jump_speed>=0;
}
inline bool settled(const CharacterObservation& s) noexcept {
    return usable(s)&&!s.attached&&s.support==Support::walkable&&s.vertical_velocity<=0.05F&&s.pending_jump_speed==0;
}

enum class CameraMode : std::uint8_t { third_person, first_person };
enum class CameraAnchor : std::uint8_t { unavailable, character, carrier };
enum class ControlOwner : std::uint8_t { none, character, vehicle };
enum class MountIntent : std::uint8_t { none, enter, exit };
enum class MotionCue : std::uint8_t {
    unavailable, idle, gather, takeoff, ascending, descending, landing, tail_brace, seated,
    kick_windup, kick_accent, kick_recover, kick_charge, box_windup, box_accent, box_recover
};
struct Parameters {
    // Caps/bonus contract follow the shared human gait; no duplicate ground-speed controller.
    float cruise_speed=shared_walk::walk_speed(1,true,false,false), sprint_speed=shared_walk::walk_speed(1,true,true,false);
    float air_acceleration=4.0F, brace_deceleration=24.0F;
    float hop_speed=4.1F, sprint_hop_speed=4.8F; // explicit manual X only
    float enter_max_speed=2.8F;
    unsigned attempt_gap_ticks=12, buffered_hop_ticks=24, landing_min_ticks=8, landing_max_ticks=20;
};
inline bool valid(const Parameters& p) noexcept {
    const auto range=[](float x,float lo,float hi){return std::isfinite(x)&&x>=lo&&x<=hi;};
    return range(p.cruise_speed,0.5F,15)&&range(p.sprint_speed,p.cruise_speed,20)&&
           range(p.air_acceleration,0.1F,10)&&range(p.brace_deceleration,1,100)&&
           range(p.hop_speed,0.5F,10)&&range(p.sprint_hop_speed,p.hop_speed,12)&&
           range(p.enter_max_speed,0,p.sprint_speed)&&p.attempt_gap_ticks>=1&&p.attempt_gap_ticks<=120&&
           p.buffered_hop_ticks<=120&&p.landing_min_ticks>=1&&p.landing_min_ticks<=p.landing_max_ticks&&p.landing_max_ticks<=120;
}
// Immutable ordinary travel demand from this exact locomotion tick. Keep
// player response separate from explicit hop, brace, attachment and animation.
// A gameplay speed bonus may re-evaluate the shared controller from the
// authoritative measured velocity once, rather than multiply its output and
// feed that inflated velocity back through the next closed-loop tick.
struct TravelDemand {
    Planar move{};
    bool configured=false,analog_control=false,sprint=false,jog=false,explicit_pace=false;
};
inline bool valid(const TravelDemand& demand) noexcept {
    return demand.configured&&finite(demand.move)&&magnitude(demand.move)<=1.00001F;
}
inline Planar travel_velocity_command(const CharacterObservation& observed,const TravelDemand& demand,
                                      const Parameters& p,float requested_scale=1.F) noexcept {
    if(!usable(observed)||observed.attached||!valid(p)||!valid(demand)||
       !std::isfinite(requested_scale)||requested_scale<1.F||requested_scale>2.F)return {};
    // Normalize observed movement into the unboosted controller's space;
    // the normalized target and measured velocity use the SAME scale. This
    // preserves original response at scale==1, bounded boosted pace and
    // deceleration to zero. It also scales response proportionally to a boost,
    // not repeatedly across ticks. No duplicated ground acceleration rules.
    const float scale=std::min(requested_scale,20.F/p.sprint_speed);
    const Planar measured=limited({observed.measured_velocity.x/scale,observed.measured_velocity.z/scale},p.sprint_speed);
    Planar normal{};
    if(observed.support==Support::walkable){
        const float pace=shared_walk::walk_speed(magnitude(demand.move),!demand.explicit_pace&&demand.analog_control,demand.sprint,demand.jog);
        const auto cmd=demand.explicit_pace
            ?shared_walk::ground_velocity_command_at_pace({measured.x,measured.z},{demand.move.x,demand.move.z},demand.analog_control,pace,tick_seconds)
            :shared_walk::ground_velocity_command({measured.x,measured.z},{demand.move.x,demand.move.z},demand.analog_control,demand.sprint,demand.jog,tick_seconds);
        normal=limited({cmd.x,cmd.y},p.sprint_speed);
    }else{
        const float speed=shared_walk::walk_speed(magnitude(demand.move),!demand.explicit_pace&&demand.analog_control,demand.sprint,demand.jog);
        normal=limited(approach(measured,{demand.move.x*speed,demand.move.z*speed},p.air_acceleration*tick_seconds),p.sprint_speed);
    }
    return limited({normal.x*scale,normal.z*scale},p.sprint_speed*scale);
}
struct MovementIntent {
    ControlOwner owner=ControlOwner::none;
    bool send_character=false, neutral_vehicle=false;
    Planar desired{};
    float jump_speed=0; // nonzero is a one-tick request, not evidence it succeeded
    MountIntent mount=MountIntent::none;
    CameraMode camera=CameraMode::third_person;
    CameraAnchor anchor=CameraAnchor::unavailable;
    bool camera_changed=false, landed=false, tail_braced=false;
    MotionCue cue=MotionCue::unavailable;
    float gait_weight=0; // normalized observed planar speed; clip selection belongs to authored rig binding
    TravelDemand travel{}; // only ordinary player-driven ground/air motion
};
class Locomotion {
    Parameters p_;
    CameraMode camera_=CameraMode::third_person;
    bool previous_valid_=false, previous_attached_=false, saw_air_=false, gait_active_=false;
    float strongest_descent_=0;
    unsigned attempt_wait_=0, hop_buffer_=0, landing_wait_=0;
    void clear_foot() noexcept {
        saw_air_=gait_active_=false;strongest_descent_=0;hop_buffer_=landing_wait_=attempt_wait_=0;
    }
    static void decrement(unsigned& n) noexcept { if(n>0)--n; }
public:
    explicit Locomotion(Parameters p={}) : p_(p) {
        if(!valid(p))throw std::invalid_argument("invalid Palmetto movement tuning");
    }
    const Parameters& parameters() const noexcept {return p_;}
    void suspend() noexcept {clear_foot();previous_valid_=previous_attached_=false;}
    // Call once per authoritative fixed tick. The next observation, not the
    // returned intent, decides whether a jump/attachment succeeded.
    MovementIntent step(InputFrame input,const CharacterObservation& observed) noexcept {
        MovementIntent out{};out.camera=camera_;
        if(!usable(observed)){
            clear_foot();previous_valid_=false;previous_attached_=false;return out;
        }
        if(input.focused&&input.camera_pressed){
            camera_=camera_==CameraMode::third_person?CameraMode::first_person:CameraMode::third_person;
            out.camera=camera_;out.camera_changed=true;
        }
        if(observed.attached){
            clear_foot();previous_valid_=previous_attached_=true;
            out.owner=ControlOwner::vehicle;out.anchor=CameraAnchor::carrier;out.cue=MotionCue::seated;
            out.neutral_vehicle=!input.focused;
            if(input.focused&&input.interact_pressed){out.mount=MountIntent::exit;out.neutral_vehicle=true;}
            return out;
        }
        // Reacquire measured support-relative velocity on every tick; collision
        // or carrier state cannot be overwritten by a stale desired-speed accumulator.
        if(!previous_valid_||previous_attached_)clear_foot();
        previous_valid_=true;previous_attached_=false;
        out.owner=ControlOwner::character;out.anchor=CameraAnchor::character;out.send_character=true;
        decrement(attempt_wait_);decrement(hop_buffer_);decrement(landing_wait_);
        const bool ground=observed.support==Support::walkable;
        const Planar measured=limited(observed.measured_velocity,p_.sprint_speed);
        const float actual_speed=magnitude(measured);
        out.gait_weight=std::clamp(actual_speed/p_.sprint_speed,0.0F,1.0F);
        if(!ground){
            if(observed.support==Support::airborne||observed.support==Support::unsupported)saw_air_=true;
            if(saw_air_)strongest_descent_=std::max(strongest_descent_,std::clamp(-observed.vertical_velocity,0.0F,30.0F));
        }else if(saw_air_){
            out.landed=true;
            const unsigned extra=static_cast<unsigned>(std::min(static_cast<float>(p_.landing_max_ticks-p_.landing_min_ticks),strongest_descent_*2));
            landing_wait_=p_.landing_min_ticks+extra;saw_air_=false;strongest_descent_=0;
        }
        if(!input.focused){
            gait_active_=false;hop_buffer_=0;out.desired={};
        }else{
            input.move=limited(input.move,1);
            const bool brace=input.tail_brace&&settled(observed);
            out.tail_braced=brace;
            if(input.hop_pressed&&!input.tail_brace)hop_buffer_=p_.buffered_hop_ticks;
            if(input.tail_brace)hop_buffer_=0;
            // Enter/exit has priority over new hop. Engine still owns actual
            // proximity, slope, capsule clearance and speed validation.
            if(input.interact_pressed&&settled(observed)&&observed.vehicle_candidate&&actual_speed<=p_.enter_max_speed){
                out.mount=MountIntent::enter;out.send_character=false;hop_buffer_=0;
                out.desired={};out.cue=MotionCue::idle;return out;
            }
            if(brace)out.desired=approach(measured,{},p_.brace_deceleration*tick_seconds);
            else{
                out.travel={input.move,true,input.analog_control,input.sprint,input.jog,input.explicit_pace};
                out.desired=travel_velocity_command(observed,out.travel,p_);
            }
            // Ordinary grounded movement never requests a ballistic jump.
            // The rig loops restrained travel hops independently from capsule support.
            const bool manual=input.hop_pressed||hop_buffer_>0;
            if(!input.tail_brace&&settled(observed)&&attempt_wait_==0&&landing_wait_==0&&manual){
                out.jump_speed=input.sprint?p_.sprint_hop_speed:p_.hop_speed;
                hop_buffer_=0;attempt_wait_=p_.attempt_gap_ticks;
            }
        }
        // Actual support drives explicit jump/landing; ground-relative measured
        // speed (not held input against a wall) drives the continuous travel gait.
        // Hysteresis avoids start/stop flicker without changing movement response.
        gait_active_=ground&&input.focused&&(actual_speed>(gait_active_?.07F:.12F));
        if(!ground)out.cue=observed.vertical_velocity>0.05F?MotionCue::ascending:MotionCue::descending;
        else if(observed.pending_jump_speed>0||observed.vertical_velocity>0.05F)out.cue=MotionCue::takeoff;
        else if(out.tail_braced)out.cue=MotionCue::tail_brace;
        else if(landing_wait_>0)out.cue=MotionCue::landing;
        else if(gait_active_)out.cue=MotionCue::gather;
        else out.cue=MotionCue::idle;
        return out;
    }
};
} // namespace palmetto
