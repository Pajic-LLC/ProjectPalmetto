#pragma once
#include "arcade_reactions.hpp"
#include "rig_profile.hpp"
// Optional development bridge. Build only against the canonical externally
// supplied VICE SDK; this project never vendors engine headers or code.
#include <vice/runtime/module_api.hpp>
#include <optional>
#include <cstring>

namespace palmetto::vice_bridge {
namespace sdk=vice::runtime::module;
inline bool equal(sdk::EntityId a,sdk::EntityId b) noexcept {
    return std::memcmp(a.bytes,b.bytes,sizeof(a.bytes))==0;
}
inline bool present(sdk::EntityId id) noexcept {return !equal(id,{});}
inline bool finite(sdk::Vector3 v) noexcept {return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
struct Observation {
    sdk::EntityId actor{},carrier{};
    CharacterObservation game{};
};
inline Observation observe(sdk::Context& context,sdk::EntityId actor,bool selected_live_candidate) noexcept {
    Observation out{};out.actor=actor;
    if(!present(actor))return out;
    sdk::CharacterSnapshot c{};sdk::CharacterAttachmentSnapshot carrier{};
    if(context.read_character(actor,c)!=sdk::Result::success||context.read_character_attachment(actor,carrier)!=sdk::Result::success||c.size<sizeof(c)||carrier.size<sizeof(carrier)||carrier.attached>1)return out;
    Support support;
    switch(c.ground_state){
        case sdk::CharacterGroundState::grounded:support=Support::walkable;break;
        case sdk::CharacterGroundState::steep_ground:support=Support::steep;break;
        case sdk::CharacterGroundState::unsupported:support=Support::unsupported;break;
        case sdk::CharacterGroundState::airborne:support=Support::airborne;break;
        default:return out;
    }
    if(carrier.attached){
        sdk::VehicleSnapshot vehicle{};
        // This prototype only routes mounted controls for an actual vehicle.
        // Other kinds of carrier remain untouched, not guessed as a drivable car.
        if(!present(carrier.carrier)||context.read_vehicle(carrier.carrier,vehicle)!=sdk::Result::success||vehicle.size<sizeof(vehicle))return out;
        out.carrier=carrier.carrier;
    }
    out.game={true,carrier.attached!=0,selected_live_candidate,support,{c.velocity.x,c.velocity.z},c.velocity.y,c.pending_jump_speed};
    if(!usable(out.game))out.game.available=false;
    return out;
}
// Every ID, anchor and limit comes from a real authored private test scene.
// There are intentionally no defaults that could impersonate a particular car.
struct VehicleBinding {
    sdk::EntityId vehicle{};
    sdk::Vector3 seat_anchor{},exit_anchor{};
    float reach=0,exit_speed=0,exit_drop=0;
};
inline bool valid_binding(const VehicleBinding& b) noexcept {
    return present(b.vehicle)&&finite(b.seat_anchor)&&finite(b.exit_anchor)&&std::isfinite(b.reach)&&b.reach>0&&
        std::isfinite(b.exit_speed)&&b.exit_speed>=0&&std::isfinite(b.exit_drop)&&b.exit_drop>=0;
}
struct MotionReceipt {
    bool character_attempted=false, movement_retry=false, vehicle_neutral_attempted=false, mount_attempted=false;
    sdk::Result character=sdk::Result::unavailable,retry=sdk::Result::unavailable,
                vehicle_neutral=sdk::Result::unavailable,mount=sdk::Result::unavailable;
};
inline bool route_existing_vehicle_controls(const Observation& obs,const MovementIntent& intent) noexcept {
    return usable(obs.game)&&obs.game.attached&&present(obs.carrier)&&intent.owner==ControlOwner::vehicle&&
           intent.mount==MountIntent::none&&!intent.neutral_vehicle;
}
inline MotionReceipt apply(sdk::Context& context,const Observation& obs,const MovementIntent& intent,
                           const std::optional<VehicleBinding>& binding={}) noexcept {
    MotionReceipt r{};
    if(!usable(obs.game)||!present(obs.actor))return r;
    if(obs.game.attached){
        if(intent.owner!=ControlOwner::vehicle||!present(obs.carrier))return r;
        if(intent.neutral_vehicle||intent.mount==MountIntent::exit){
            r.vehicle_neutral_attempted=true;
            r.vehicle_neutral=context.control_vehicle(obs.carrier,0,0,1);
        }
        if(intent.mount==MountIntent::exit&&binding&&valid_binding(*binding)&&equal(binding->vehicle,obs.carrier)&&
                r.vehicle_neutral==sdk::Result::success){
            r.mount_attempted=true;r.mount=context.detach_character(obs.actor,binding->exit_anchor,binding->exit_speed,binding->exit_drop);
        }
        // Existing game vehicle controller, not this layer, owns driving.
        return r;
    }
    if(intent.owner!=ControlOwner::character)return r;
    if(intent.mount==MountIntent::enter){
        if(settled(obs.game)&&obs.game.vehicle_candidate&&binding&&valid_binding(*binding)){
            sdk::VehicleSnapshot v{};
            if(context.read_vehicle(binding->vehicle,v)==sdk::Result::success&&v.size>=sizeof(v)){
                r.mount_attempted=true;r.mount=context.attach_character(obs.actor,binding->vehicle,binding->seat_anchor,binding->reach);
            }
        }
        return r; // never both attach and walk in the same tick
    }
    if(!intent.send_character||intent.mount!=MountIntent::none||!palmetto::finite(intent.desired)||!std::isfinite(intent.jump_speed)||intent.jump_speed<0)return r;
    if(intent.jump_speed>0&&!settled(obs.game))return r;
    const sdk::Vector3 horizontal{intent.desired.x,0,intent.desired.z};
    r.character_attempted=true;r.character=context.control_character(obs.actor,horizontal,intent.jump_speed);
    if(intent.jump_speed>0&&r.character==sdk::Result::not_grounded){
        // The documented SDK rejects the complete jump/motion request on this
        // particular support race. Preserve movement only, never retry jump.
        r.movement_retry=true;r.retry=context.control_character(obs.actor,horizontal,0);
    }
    return r;
}
using ::palmetto::ClipBinding;
struct AnimationReceipt { bool attempted=false; sdk::Result result=sdk::Result::unavailable; };
class AnimationRouter {
    sdk::EntityId actor_{};
    MotionCue last_cue_=MotionCue::unavailable;
    ClipBinding last_{};
    bool active_=false;
public:
    AnimationReceipt apply_charge_mix(sdk::Context& context,const Observation& observed,ChargeBlendBinding bind,float fraction) noexcept {
        // Only two externally verified static held-pose clips may drive the
        // anticipation mix. Actual VICE supports rate zero; no animation restart.
        if(!usable(observed.game)||observed.game.attached||!present(observed.actor)||!bind.configured||bind.low==bind.full||
           !std::isfinite(fraction)||fraction<0||fraction>1)return {};
        sdk::AnimationSnapshot actual{};
        if(context.read_animation(observed.actor,actual)!=sdk::Result::success||actual.size<sizeof(actual))return {};
        auto result=context.control_animation_mix(observed.actor,bind.low,bind.full,fraction,0);
        active_=false; // a subsequent tap/release clip must start a new instance
        return {true,result};
    }
    AnimationReceipt apply(sdk::Context& context,const Observation& observed,MotionCue cue,ClipBinding clip) noexcept {
        if(!usable(observed.game)||!present(observed.actor)||cue==MotionCue::unavailable||!clip.configured||!std::isfinite(clip.rate)||clip.rate<=0){active_=false;return {};}
        const bool continuity=clip.continuity_group!=0&&last_.continuity_group==clip.continuity_group&&last_.playback_instance==clip.playback_instance;
        bool new_clip=!active_||!equal(actor_,observed.actor)||last_.clip!=clip.clip||
            last_.continuity_group!=clip.continuity_group||last_.playback_instance!=clip.playback_instance||
            (last_cue_!=cue&&!continuity);
        // A real rig is mandatory. No magic clip index or fabricated success.
        sdk::AnimationSnapshot actual{};
        if(context.read_animation(observed.actor,actual)!=sdk::Result::success||actual.size<sizeof(actual)){active_=false;return {};}
        new_clip=new_clip||actual.clip!=clip.clip||(clip.looping&&actual.playing==0);
        // Do not reactivate a completed non-looping cue on every fixed tick.
        if(!new_clip&&actual.rate==clip.rate&&(actual.looping!=0)==clip.looping){
            // Update semantic cue even during an uninterrupted authored cycle.
            last_cue_=cue;return {false,sdk::Result::success};
        }
        auto result=context.control_animation(observed.actor,clip.clip,clip.rate,true,clip.looping,new_clip);
        if(result==sdk::Result::success){actor_=observed.actor;last_=clip;last_cue_=cue;active_=true;}
        else active_=false;
        return {true,result};
    }
};
// Existing collision-aware follow and first-person rigs provide the pose/lens.
// This function only validates the routing and uses the actual SDK callbacks.
struct CameraFrame {
    CameraMode mode=CameraMode::third_person;CameraAnchor anchor=CameraAnchor::unavailable;
    sdk::EntityId camera{};sdk::CameraPose pose{};std::optional<sdk::CameraLens> lens;
};
struct CameraReceipt { bool pose_attempted=false,lens_attempted=false;
    sdk::Result pose=sdk::Result::unavailable,lens=sdk::Result::unavailable; };
inline CameraReceipt apply_camera(sdk::Context& context,const Observation& obs,const MovementIntent& intent,const CameraFrame& frame) noexcept {
    if(!usable(obs.game)||!present(frame.camera)||frame.mode!=intent.camera||frame.anchor!=intent.anchor||
       frame.anchor!=(obs.game.attached?CameraAnchor::carrier:CameraAnchor::character))return {};
    CameraReceipt r{};r.pose_attempted=true;r.pose=context.set_camera_pose(frame.camera,frame.pose);
    if(r.pose==sdk::Result::success&&frame.lens){r.lens_attempted=true;r.lens=context.set_camera_lens(frame.camera,*frame.lens);}
    return r;
}
// Read-only functionality probe. The existing authored radio manager owns
// stations, playback continuity, assets, listener policy and user input.
// Missing program ABI/output is explicitly unavailable, never synthesized.
struct RadioObservation { bool available=false;sdk::AudioProgramSnapshot program{}; };
inline RadioObservation observe_existing_radio(sdk::Context& context,sdk::EntityId program_output) noexcept {
    RadioObservation out{};
    if(present(program_output)&&context.read_audio_program(program_output,out.program)==sdk::Result::success){
        const auto& p=out.program;
        out.available=p.size>=sizeof(p)&&p.cue_count>0&&p.cue_index<p.cue_count&&p.cycle_frames>0&&
            p.program_frame<p.cycle_frames&&p.cue_frame<=p.program_frame;
        if(!out.available)out.program={};
    }
    return out;
}
} // namespace palmetto::vice_bridge
