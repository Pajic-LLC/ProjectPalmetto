#pragma once
#include "vice_bridge.hpp"
#include "context_controls.hpp"
#include <span>
#include <string_view>
#include <array>
#include <optional>

namespace palmetto {
namespace sdk=vice::runtime::module;
inline std::optional<sdk::EntityId> parse_uuid(std::string_view text) noexcept {
    if(text.size()!=36||text[8]!='-'||text[13]!='-'||text[18]!='-'||text[23]!='-')return std::nullopt;
    const auto digit=[](char c)->int {if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;return -1;};
    sdk::EntityId id{};unsigned n=0;int high=-1;
    for(std::size_t i=0;i<text.size();++i){
        if(i==8||i==13||i==18||i==23)continue;
        const int value=digit(text[i]);if(value<0)return std::nullopt;
        if(high<0)high=value;else{id.bytes[n++]=static_cast<std::uint8_t>(16*high+value);high=-1;}
    }
    if(n!=16||high!=-1||!vice_bridge::present(id))return std::nullopt;
    return id;
}
struct RadioCueSpec {std::string_view entity,title,creator;};
struct RadioStationSpec {std::string_view output,label;std::span<const RadioCueSpec> cues;std::uint64_t initial_phase=0;};
struct SceneSpec {
    // Seven world roles; optional radio has no media or fabricated receiver.
    std::string_view project,environment,spawn,actor,camera,vehicle;
    std::array<std::string_view,8> npcs{};
    std::string_view existing_radio_probe{};
    std::span<const RadioStationSpec> own_radio{};
    std::span<const NamedClip> cooked_rig{};
    bool reviewed_static_charge_pair=false,require_fresh_spawn=true,require_camera_collision=true;
    sdk::Vector3 seat_anchor{},exit_anchor{},cabin_eye{};
    float mount_reach=0,exit_speed=0,exit_drop=0,actor_eye_height=0,model_forward_yaw_offset=0;
    std::optional<StrikeParameters> inspected_timing;
};
struct SceneRoles {
    sdk::EntityId project{},environment{},spawn{},actor{},camera{},vehicle{},radio_probe{};
    std::array<sdk::EntityId,8> npcs{};
};
inline std::optional<SceneRoles> resolve_roles(const SceneSpec& spec) noexcept {
    SceneRoles result{};
    std::array<sdk::EntityId,15> used{};unsigned count=0;
    const auto add=[&](std::string_view text,sdk::EntityId& out,bool required){
        if(text.empty())return !required;
        const auto id=parse_uuid(text);if(!id||count>=used.size())return false;
        for(unsigned i=0;i<count;++i)if(vice_bridge::equal(*id,used[i]))return false;
        used[count++]=*id;out=*id;return true;
    };
    if(!add(spec.project,result.project,true)||!add(spec.environment,result.environment,true)||!add(spec.spawn,result.spawn,true)||
       !add(spec.actor,result.actor,true)||!add(spec.camera,result.camera,true)||!add(spec.vehicle,result.vehicle,true))return std::nullopt;
    unsigned npc_count=0;
    for(unsigned i=0;i<spec.npcs.size();++i){if(!add(spec.npcs[i],result.npcs[i],false))return std::nullopt;if(vice_bridge::present(result.npcs[i]))++npc_count;}
    if(!npc_count||!add(spec.existing_radio_probe,result.radio_probe,false))return std::nullopt;
    if(!vice_bridge::finite(spec.seat_anchor)||!vice_bridge::finite(spec.exit_anchor)||!vice_bridge::finite(spec.cabin_eye)||
       !std::isfinite(spec.mount_reach)||spec.mount_reach<=0||!std::isfinite(spec.exit_speed)||spec.exit_speed<0||
       !std::isfinite(spec.exit_drop)||spec.exit_drop<0||!std::isfinite(spec.actor_eye_height)||spec.actor_eye_height<=0||!std::isfinite(spec.model_forward_yaw_offset)||std::abs(spec.model_forward_yaw_offset)>3.141593F)return std::nullopt;
    if(spec.inspected_timing&&!valid(*spec.inspected_timing))return std::nullopt;
    return result;
}
inline bool read_spatial(sdk::Context& context,sdk::EntityId id,sdk::EntitySnapshot& out) noexcept {
    if(!vice_bridge::present(id)||context.read_entity(id,out)!=sdk::Result::success||out.size<sizeof(out)||
       !vice_bridge::equal(id,out.id)||!(out.flags&1U)||out.fidelity!=2)return false;
    for(double v:out.position)if(!std::isfinite(v))return false;
    for(float v:out.rotation)if(!std::isfinite(v))return false;
    return true;
}
inline bool validate_scene(sdk::Context& context,const SceneSpec& spec,const SceneRoles& ids) noexcept {
    sdk::EntitySnapshot environment{},spawn{},actor{},camera{},vehicle{};
    if(!read_spatial(context,ids.environment,environment)||!read_spatial(context,ids.spawn,spawn)||!read_spatial(context,ids.actor,actor)||
       !read_spatial(context,ids.camera,camera)||!read_spatial(context,ids.vehicle,vehicle))return false;
    if(!(actor.flags&4U)||(camera.flags&6U)||!(vehicle.flags&2U)||actor.region!=spawn.region||actor.region!=camera.region||actor.region!=vehicle.region)return false;
    if(spec.require_fresh_spawn&&std::hypot(actor.position[0]-spawn.position[0],actor.position[1]-spawn.position[1],actor.position[2]-spawn.position[2])>0.5)return false;
    sdk::CameraPose cp{};sdk::VehicleSnapshot vp{};
    if(context.read_camera_pose(ids.camera,cp)!=sdk::Result::success||cp.size<sizeof(cp)||
       context.read_vehicle(ids.vehicle,vp)!=sdk::Result::success||vp.size<sizeof(vp)||!vice_bridge::observe(context,ids.actor,true).game.available)return false;
    for(auto id:ids.npcs)if(vice_bridge::present(id)){
        sdk::EntitySnapshot e{};sdk::CharacterSnapshot c{};
        if(!read_spatial(context,id,e)||!(e.flags&4U)||context.read_character(id,c)!=sdk::Result::success||c.size<sizeof(c))return false;
    }
    return true;
}
} // namespace palmetto
