#pragma once
#include "locomotion.hpp"
#include "contact_gait.hpp"
#include <optional>
#include <span>
#include <string_view>

namespace palmetto {
// Only metadata actually verified from the external cooked rig may populate
// this map. Source glTF order is not a cooked index. No clips/assets are bundled.
struct NamedClip {std::string_view name;std::uint32_t index=0;double duration_seconds=0;};
struct ChargeBlendBinding {bool configured=false;std::uint32_t low=0,full=0;};
struct ClipBinding {
    bool configured=false;std::uint32_t clip=0;float rate=1;bool looping=false;
    std::uint32_t continuity_group=0;std::uint64_t playback_instance=0;
};
class CandidateRigProfile {
    std::uint32_t idle_=0,hop_=0,fast_hop_=0,brace_=0,kick_=0,box_=0;
    double kick_duration_=0;
    std::optional<NamedClip> tap_,release_,quick_box_,drive_seated_,anticipate_low_,anticipate_full_;
    std::optional<NamedClip> travel_hop_,travel_fast_,walk_;
    std::optional<std::array<ContactGaitClip,3>> contact_{};
    std::uint32_t selected_kick_=0;
    MotionCue previous_=MotionCue::unavailable;
    std::uint64_t hop_instance_=0,kick_instance_=0,box_instance_=0;
    bool fast_=false,hop_active_=false,travel_fast_active_=false;
    CandidateRigProfile(std::uint32_t idle,std::uint32_t hop,std::uint32_t fast,std::uint32_t brace,std::uint32_t kick,std::uint32_t box,double kick_duration) noexcept
        :idle_(idle),hop_(hop),fast_hop_(fast),brace_(brace),kick_(kick),box_(box),kick_duration_(kick_duration){}
    static bool hopping(MotionCue c) noexcept {
        return c==MotionCue::takeoff||c==MotionCue::ascending||c==MotionCue::descending||c==MotionCue::landing;
    }
    static bool boxing(MotionCue c) noexcept {return c==MotionCue::box_windup||c==MotionCue::box_accent||c==MotionCue::box_recover;}
    static bool kicking(MotionCue c) noexcept {
        return c==MotionCue::kick_windup||c==MotionCue::kick_accent||c==MotionCue::kick_recover;
    }
public:
    // Candidate names are semantic labels only, not a visual acceptance or
    // bundling of the source rig. Missing/ambiguous catalog entries fail closed.
    double kick_duration_seconds() const noexcept {return kick_duration_;}
    bool grounded_travel_ready() const noexcept {return travel_hop_.has_value()&&travel_fast_.has_value();}
    const std::optional<std::array<ContactGaitClip,3>>& contact_gaits() const noexcept{return contact_;}
    std::optional<std::array<double,3>> contextual_clip_durations() const noexcept {
        if(!tap_||!release_||!quick_box_)return std::nullopt;
        return std::array<double,3>{tap_->duration_seconds,release_->duration_seconds,quick_box_->duration_seconds};
    }
    static std::optional<CandidateRigProfile> from_cooked_catalog(std::span<const NamedClip> catalog) noexcept {
        if(catalog.empty()||catalog.size()>256)return std::nullopt;
        for(std::size_t i=0;i<catalog.size();++i){
            if(catalog[i].name.empty()||catalog[i].name.size()>128||!std::isfinite(catalog[i].duration_seconds)||catalog[i].duration_seconds<=0||catalog[i].duration_seconds>600)return std::nullopt;
            for(std::size_t j=0;j<i;++j)if(catalog[i].name==catalog[j].name||catalog[i].index==catalog[j].index)return std::nullopt;
        }
        const auto get=[&](std::string_view name)->std::optional<NamedClip>{
            for(const auto& c:catalog)if(c.name==name)return c;
            return std::nullopt;
        };
        const auto idle=get("Idle"),hop=get("Hop"),fast=get("Hop_Fast"),brace=get("Lean_Back"),kick=get("Tail_Kick"),box=get("Box");
        if(!idle||!hop||!fast||!brace||!kick||!box)return std::nullopt;
        CandidateRigProfile p(idle->index,hop->index,fast->index,brace->index,kick->index,box->index,kick->duration_seconds);
        // Store only immutable numeric metadata for optional clips; discard names
        // from callers whose catalog may have a short lifetime.
        const auto optional_clip=[&](std::string_view name)->std::optional<NamedClip>{auto item=get(name);if(item)item->name={};return item;};
        p.tap_=optional_clip("Tail_Kick_Tap");p.release_=optional_clip("Tail_Kick_Release");p.quick_box_=optional_clip("Box_Quick");p.drive_seated_=optional_clip("Drive_Seated_Cabin");
        if(!p.drive_seated_)p.drive_seated_=optional_clip("Drive_Seated");
        p.anticipate_low_=optional_clip("Tail_Kick_Anticipate_Low");p.anticipate_full_=optional_clip("Tail_Kick_Anticipate_Full");
        p.travel_hop_=optional_clip("Travel_Hop");p.travel_fast_=optional_clip("Travel_Hop_Fast");p.walk_=optional_clip("Walk");
        std::array<ContactGaitClip,3> contact{};bool complete=true;
        for(std::size_t i=0;i<contact.size();++i){
            const auto candidate=get(contact_gait_names[i]);
            if(!candidate||candidate->index!=27U+i||std::abs(candidate->duration_seconds-contact_gait_durations[i])>.0001){complete=false;continue;}
            contact[i]={candidate->index,candidate->duration_seconds,contact_gait_strides[i]};
        }
        // Body-only aliases retain the measured planted-foot cycle, stride
        // and duration. Require the complete append-only triplet or reject
        // inconsistent cooked metadata; legacy packs stay exactly as before.
        constexpr std::array<std::string_view,3> body_names{
            "Travel_Plant_Walk_Body","Travel_Plant_Jog_Body","Travel_Plant_Sprint_Body"};
        const bool have_body=std::any_of(body_names.begin(),body_names.end(),
            [&](auto name){return get(name).has_value();});
        if(have_body){
            if(!complete)return std::nullopt;
            for(std::size_t i=0;i<contact.size();++i){
                const auto body=get(body_names[i]);
                if(!body||body->index!=35U+i||std::abs(body->duration_seconds-contact_gait_durations[i])>.0001)
                    return std::nullopt;
                contact[i].clip=body->index;
            }
        }
        if(complete)p.contact_=contact;
        return p;
    }
    // Actual static-pose evidence must come from the approved cooked rig's
    // visual/authoring receipt. Matching names/durations alone are NOT proof.
    ChargeBlendBinding charge_blend(bool reviewed_static_pose_pair) const noexcept {
        if(!reviewed_static_pose_pair||!anticipate_low_||!anticipate_full_||
           std::abs(anticipate_low_->duration_seconds-anticipate_full_->duration_seconds)>0.000001)return {};
        return {true,anticipate_low_->index,anticipate_full_->index};
    }
    ClipBinding select(MotionCue cue,float gait_weight,float kick_strength=0) noexcept {
        const MotionCue before=previous_;previous_=cue;
        if(cue==MotionCue::gather){
            // Grounded animation is purely visual: a continuous in-place travel
            // cycle with measured-speed cadence, not a physical jump command.
            // Hysteresis + quantized rates avoid clip churn around sprint threshold.
            hop_active_=false;
            const float gait=std::isfinite(gait_weight)?std::clamp(gait_weight,0.0F,1.0F):0.0F;
            if(before!=MotionCue::gather)travel_fast_active_=false;
            travel_fast_active_=gait>=(travel_fast_active_?.62F:.73F);
            const float rate=std::round((.50F+.55F*gait)*10.F)*.1F;
            if(grounded_travel_ready()){
                const auto& clip=travel_fast_active_?*travel_fast_:*travel_hop_;
                return {true,clip.index,rate,true,7,0};
            }
            // Old approved rigs have no restrained travel clips. Use their verified
            // lower-bob Walk, or Idle on unrigged fixture metadata; never falsely
            // mark a missing new travel gait as accepted.
            return walk_?ClipBinding{true,walk_->index,rate,true,7,0}:ClipBinding{true,idle_,1,true,3,0};
        }
        travel_fast_active_=false;
        if(hopping(cue)){
            if(!hopping(before)||(before==MotionCue::landing&&cue==MotionCue::takeoff)){
                // An isolated landing cue is not an authored landing clip.
                if(cue==MotionCue::landing){hop_active_=false;return {};}
                ++hop_instance_;hop_active_=true;fast_=std::isfinite(gait_weight)&&gait_weight>=0.73F;
            }
            if(!hop_active_||hop_instance_==0)return {};
            return {true,fast_?fast_hop_:hop_,1,false,1,hop_instance_};
        }
        hop_active_=false;
        if(kicking(cue)){
            if(!kicking(before)){
                ++kick_instance_;
                const auto& variant=kick_strength>=0.4F?release_:tap_;
                selected_kick_=variant?variant->index:kick_;
            }
            return {true,selected_kick_,1,false,2,kick_instance_};
        }
        if(boxing(cue)){
            if(!boxing(before)||(before==MotionCue::box_recover&&cue==MotionCue::box_windup))++box_instance_;
            return {true,quick_box_?quick_box_->index:box_,1,false,5,box_instance_};
        }
        if(cue==MotionCue::kick_charge)return {true,brace_,1,false,4,0};
        if(cue==MotionCue::idle)return {true,idle_,1,true,3,0};
        if(cue==MotionCue::tail_brace)return {true,brace_,1,false,4,0};
        if(cue==MotionCue::seated&&drive_seated_)return {true,drive_seated_->index,1,true,6,0};
        // No verified seated clip unless externally supplied.
        return {};
    }
};
} // namespace palmetto
