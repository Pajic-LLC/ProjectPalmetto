#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>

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
    void movement(Planar move,bool sprint,bool brace) noexcept {
        if(!frame_.focused)return;
        frame_.move=limited(move,1);frame_.sprint=sprint;frame_.tail_brace=brace;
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
    float cruise_speed=6.0F, sprint_speed=9.0F;
    float ground_acceleration=12.0F, ground_deceleration=10.0F, air_acceleration=4.0F, brace_deceleration=24.0F;
    float hop_speed=4.1F, sprint_hop_speed=4.8F, automatic_hop_min_speed=0.8F, automatic_hop_min_input=0.25F;
    float enter_max_speed=2.8F;
    unsigned attempt_gap_ticks=12, buffered_hop_ticks=24, landing_min_ticks=8, landing_max_ticks=20;
};
inline bool valid(const Parameters& p) noexcept {
    const auto range=[](float x,float lo,float hi){return std::isfinite(x)&&x>=lo&&x<=hi;};
    return range(p.cruise_speed,0.5F,15)&&range(p.sprint_speed,p.cruise_speed,20)&&
           range(p.ground_acceleration,1,80)&&range(p.ground_deceleration,1,80)&&range(p.air_acceleration,0.1F,p.ground_acceleration)&&
           range(p.brace_deceleration,p.ground_deceleration,100)&&range(p.hop_speed,0.5F,10)&&range(p.sprint_hop_speed,p.hop_speed,12)&&
           range(p.automatic_hop_min_speed,0,p.cruise_speed)&&range(p.automatic_hop_min_input,0.05F,1)&&
           range(p.enter_max_speed,0,p.sprint_speed)&&p.attempt_gap_ticks>=1&&p.attempt_gap_ticks<=120&&
           p.buffered_hop_ticks<=120&&p.landing_min_ticks>=1&&p.landing_min_ticks<=p.landing_max_ticks&&p.landing_max_ticks<=120;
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
};
class Locomotion {
    Parameters p_;
    Planar desired_{};
    CameraMode camera_=CameraMode::third_person;
    bool previous_valid_=false, previous_attached_=false, saw_air_=false;
    float strongest_descent_=0;
    unsigned attempt_wait_=0, hop_buffer_=0, landing_wait_=0;
    void clear_foot() noexcept {
        desired_={};saw_air_=false;strongest_descent_=0;hop_buffer_=landing_wait_=attempt_wait_=0;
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
        // After detaching/reacquiring, preserve the engine's measured momentum
        // where possible; never synthesize an airborne-to-ground transition.
        if(!previous_valid_||previous_attached_){
            clear_foot();desired_=limited(observed.measured_velocity,p_.sprint_speed);
        }
        previous_valid_=true;previous_attached_=false;
        out.owner=ControlOwner::character;out.anchor=CameraAnchor::character;out.send_character=true;
        decrement(attempt_wait_);decrement(hop_buffer_);decrement(landing_wait_);
        const bool ground=observed.support==Support::walkable;
        const float actual_speed=magnitude(limited(observed.measured_velocity,p_.sprint_speed));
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
            desired_={};hop_buffer_=0;out.desired={};
        }else{
            input.move=limited(input.move,1);
            const float input_strength=magnitude(input.move);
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
            const float speed=input.sprint?p_.sprint_speed:p_.cruise_speed;
            const Planar target=brace?Planar{}:Planar{input.move.x*speed,input.move.z*speed};
            const float rate=brace?p_.brace_deceleration:(!ground?p_.air_acceleration:
                                             (input_strength>0?p_.ground_acceleration:p_.ground_deceleration));
            desired_=limited(approach(desired_,target,rate*tick_seconds),p_.sprint_speed);
            out.desired=desired_;
            const bool automatic=input_strength>=p_.automatic_hop_min_input&&magnitude(desired_)>=p_.automatic_hop_min_speed;
            const bool manual=input.hop_pressed||hop_buffer_>0;
            if(!input.tail_brace&&settled(observed)&&attempt_wait_==0&&landing_wait_==0&&(manual||automatic)){
                out.jump_speed=input.sprint?p_.sprint_hop_speed:p_.hop_speed;
                hop_buffer_=0;attempt_wait_=p_.attempt_gap_ticks;
            }
        }
        // Animation follows actual support/pending state. A rejected command
        // is not a takeoff; repeated grounded requests are rate-limited.
        if(!ground)out.cue=observed.vertical_velocity>0.05F?MotionCue::ascending:MotionCue::descending;
        else if(observed.pending_jump_speed>0||observed.vertical_velocity>0.05F)out.cue=MotionCue::takeoff;
        else if(out.tail_braced)out.cue=MotionCue::tail_brace;
        else if(landing_wait_>0)out.cue=MotionCue::landing;
        else if(actual_speed>0.15F||magnitude(out.desired)>0.15F||out.jump_speed>0)out.cue=MotionCue::gather;
        else out.cue=MotionCue::idle;
        return out;
    }
};
} // namespace palmetto
