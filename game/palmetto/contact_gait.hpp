#pragma once
#include "locomotion.hpp"
#include <array>
#include <optional>
#include <string_view>

namespace palmetto {
// Travel is sampled from consecutive accepted actual physics positions.
// Subtract platform movement once; a support transition, airborne frame or
// teleport breaks continuity. Velocity alone is never fabricated displacement.
class GroundTravelTracker {
    CharacterObservation previous_{};
    bool ready_=false;
public:
    void reset() noexcept {ready_=false;}
    struct Sample { bool valid=false;double distance=0; };
    Sample observe(const CharacterObservation& now) noexcept {
        const bool good=usable(now)&&!now.attached&&now.support==Support::walkable&&
            now.pending_jump_speed==0&&now.vertical_velocity<=.05F&&now.actual_position_valid&&
            std::isfinite(now.position_x)&&std::isfinite(now.position_z)&&finite(now.ground_velocity);
        if(!good){reset();return {};}
        auto last=previous_;const bool continuous=ready_&&last.support_id==now.support_id;
        previous_=now;ready_=true;
        if(!continuous)return {true,0.0};
        const double x=(now.position_x-last.position_x)-.5*(static_cast<double>(now.ground_velocity.x)+last.ground_velocity.x)*tick_seconds;
        const double z=(now.position_z-last.position_z)-.5*(static_cast<double>(now.ground_velocity.z)+last.ground_velocity.z)*tick_seconds;
        const double d=std::hypot(x,z);
        // Exact physics sample only; never catch up through a teleport/load.
        if(!std::isfinite(d)||d>.20)return {false,0.0};
        return {true,d<.000001?0.0:d};
    }
};
struct ContactGaitClip {std::uint32_t clip=0;double duration=0,stride=0;};
inline constexpr std::array<std::string_view,3> contact_gait_names{"Travel_Plant_Walk","Travel_Plant_Jog","Travel_Plant_Sprint"};
inline constexpr std::array<double,3> contact_gait_durations{.6,.5,56.0/120.0};
inline constexpr std::array<double,3> contact_gait_strides{.64,1.10,1.60};
// A clip switch is allowed only at the actual readback loop seam. The three
// authored clips share the exact Idle mid-stance pose at the seam. Carry the
// sub-step remainder into the next clip so actual distance is not discarded.
class ContactCadence {
    int active_=-1;
    double carry_=0;
    bool seam_pending_=false;
    static int preference(float speed,int old) noexcept {
        if(old==2&&speed>=2.9F)return 2;
        if(speed>=3.12F)return 2;
        if(old>=1&&speed>=1.50F)return 1;
        return speed>=1.72F?1:0;
    }
public:
    struct Readback {std::uint32_t clip=0;double time=0,duration=0;bool playing=false,looping=false;};
    struct Command {std::uint32_t clip=0;float rate=0;bool restart=false;};
    void reset() noexcept {active_=-1;carry_=0;seam_pending_=false;}
    std::optional<Command> step(const std::array<ContactGaitClip,3>& clips,GroundTravelTracker::Sample sample,
                               float measured_speed,Readback actual) noexcept {
        if(!sample.valid||!std::isfinite(sample.distance)||sample.distance<0||sample.distance>.20||
            !std::isfinite(measured_speed)||measured_speed<0||!std::isfinite(actual.time)||actual.time<0){
            reset();return {};
        }
        for(std::size_t i=0;i<clips.size();++i)if(!std::isfinite(clips[i].duration)||std::abs(clips[i].duration-contact_gait_durations[i])>.0001||
            clips[i].stride!=contact_gait_strides[i]||clips[i].clip>=64U){reset();return {};}
        const int desired=preference(measured_speed,active_);
        bool restart=active_<0||actual.clip!=clips[static_cast<std::size_t>(active_)].clip||!actual.playing||!actual.looping;
        if(restart){active_=desired;carry_=0;seam_pending_=false;}
        const auto seam=[&](){const auto dur=clips[static_cast<std::size_t>(active_)].duration;
            return std::isfinite(actual.duration)&&std::abs(actual.duration-dur)<.0001&&
                (actual.time<.00001||std::abs(actual.time-dur)<.00001);};
        if(!restart&&active_!=desired&&seam()){
            active_=desired;restart=true;seam_pending_=false;
        }
        const auto& current=clips[static_cast<std::size_t>(active_)];
        if(!restart&&(!std::isfinite(actual.duration)||std::abs(actual.duration-current.duration)>.0001||
            actual.time>current.duration+.00001)){reset();return {};}
        double available=sample.distance+carry_;carry_=0;
        if(!restart&&active_!=desired&&!seam_pending_){
            const double remaining=std::max(0.0,current.duration-actual.time)*current.stride/current.duration;
            if(remaining<=available){carry_=available-remaining;available=remaining;seam_pending_=true;}
        }else if(seam_pending_){
            // Read back exact solver/animation seam before a switch. If a
            // backend failed to reach it, don't keep advancing on a guess.
            seam_pending_=false;
            if(!seam()&&!restart){reset();return {};}
        }
        // SDK allows rate zero (paused pose). No positive minimum, no cadence
        // running in place against a wall. Cap corrupt state; don't bank it.
        const double ideal=available/current.stride*current.duration/tick_seconds;
        if(!std::isfinite(ideal)||ideal>8.0){reset();return {};}
        return Command{current.clip,static_cast<float>(ideal),restart};
    }
};
} // namespace palmetto
