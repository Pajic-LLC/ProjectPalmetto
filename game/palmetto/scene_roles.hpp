#pragma once
#include "vice_bridge.hpp"
#include "context_controls.hpp"
#include "interaction_window.hpp"
#include "commerce_spec.hpp"
#include "radio_display.hpp"
#include "local_radio_provider.hpp"
#include "signature_emote.hpp"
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
struct CapsuleGeometry {float height=0,radius=0;};
struct VehicleOrbitBox { sdk::Vector3 minimum{}, maximum{}; };
// Measured complete visual exterior boxes in chassis-local +Y-up/+Z-forward space
// (measured_camera_bounds). Profile names are generic; private staging maps each
// profile to its own vehicle.
inline constexpr VehicleOrbitBox vehicle_orbit_box_profile_a{{-0.954507107F,-0.720000029F,-2.309999785F},{0.954507107F,0.613141298F,2.189301818F}};
inline constexpr VehicleOrbitBox vehicle_orbit_box_profile_b{{-1.09884262085F,-0.52086880507F,-2.48954057693F},{1.09837412834F,0.89512860775F,2.22892069817F}};
inline constexpr VehicleOrbitBox vehicle_orbit_box_profile_c{{-1.0587897312633419F,-0.558919277459174F,-2.646859588614298F},{1.0587896356162259F,0.9496396330781194F,2.4565690223941363F}};
struct InteractionProfile {bool reviewed_geometry=false;float radius=0,vertical=0;CapsuleGeometry actor{};std::array<CapsuleGeometry,8> npcs{};InteractionWindow window{};bool arcade_proximity_assist=false;};
inline bool valid_capsule(CapsuleGeometry capsule) noexcept {
    return std::isfinite(capsule.height)&&std::isfinite(capsule.radius)&&capsule.radius>0&&capsule.height>2*capsule.radius&&capsule.height<=20;
}
inline bool matches_capsule(const sdk::CharacterSnapshot& actual,CapsuleGeometry expected) noexcept {
    return actual.size>=sizeof(actual)&&valid_capsule(expected)&&std::isfinite(actual.height)&&std::isfinite(actual.radius)&&
        std::abs(actual.height-expected.height)<0.0001F&&std::abs(actual.radius-expected.radius)<0.0001F;
}
struct SceneSpec {
    // Seven world roles; optional radio has no media or fabricated receiver.
    std::string_view project,environment,spawn,actor,camera,vehicle;
    std::array<std::string_view,8> npcs{};
    std::string_view existing_radio_probe{};
    std::span<const RadioStationSpec> own_radio{};
    std::span<const NamedClip> cooked_rig{};
    bool neutral_fixture=false,disable_interactions=false,reviewed_rig_geometry=false,reviewed_static_charge_pair=false,require_fresh_spawn=true,require_camera_collision=true;
    std::optional<InteractionProfile> interaction;
    sdk::Vector3 seat_anchor{},exit_anchor{},cabin_eye{};
    float mount_reach=0,exit_speed=0,exit_drop=0,actor_eye_height=0,model_forward_yaw_offset=0;
    std::optional<StrikeParameters> inspected_timing;
    CommerceSpec commerce{}; // explicit game-owned optional role catalogue
    std::span<const radio_display::Selection> radio_wheel_slots{}; // exact optional sparse positions
    radio_display::Observer radio_observer=nullptr;
    radio_display::LocalRadioSpec local_radio{};
    SignatureEmoteAdmission signature_emote{};
    std::optional<VehicleOrbitBox> vehicle_orbit_bounds{};
    bool enable_drivetrain_hud=true;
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
    if(spec.disable_interactions&&spec.interaction)return std::nullopt;
    if(spec.interaction&&(!spec.interaction->reviewed_geometry||!valid_interaction_window(spec.interaction->window,spec.interaction->radius,spec.interaction->vertical)||!std::isfinite(spec.interaction->radius)||
        !std::isfinite(spec.interaction->vertical)||spec.interaction->radius<=0||spec.interaction->radius>9||
        spec.interaction->vertical<=0||spec.interaction->vertical>5||!valid_capsule(spec.interaction->actor)))return std::nullopt;
    if(spec.interaction)for(unsigned n=0;n<spec.npcs.size();++n){const auto shape=spec.interaction->npcs[n];
        if(spec.npcs[n].empty()?(shape.height!=0||shape.radius!=0):!valid_capsule(shape))return std::nullopt;
    }
    return result;
}
inline bool exact_neutral_fixture(const SceneSpec& s) noexcept {
    return s.neutral_fixture&&!signature_requested(s.signature_emote)&&!s.disable_interactions&&!s.reviewed_rig_geometry&&!s.reviewed_static_charge_pair&&!s.interaction&&s.cooked_rig.empty()&&!s.inspected_timing&&
        s.own_radio.empty()&&!s.local_radio.present()&&s.radio_wheel_slots.empty()&&!s.radio_observer&&s.existing_radio_probe.empty()&&s.require_fresh_spawn&&
        s.project=="a2cdfdf3-6cd6-5b14-ab10-0b71f185f61d"&&s.environment=="209a209f-3796-5790-9afc-7861030106e1"&&
        s.spawn=="957dbcc9-1c9a-5ed4-8c43-3f3f370b854e"&&s.actor=="01e897f3-5206-5707-b6e6-c01b5f54ad8c"&&
        s.camera=="67ce813c-4e59-58e1-a058-ef7ba68e0086"&&s.vehicle=="68614905-9e75-5be5-b366-1275686b8409"&&
        s.npcs[0]=="6c46d2e3-0279-5271-91b1-53f4b75fda68"&&s.npcs[1]=="de4b9dd6-a7e9-5efd-b38d-3e38a979858a"&&
        std::all_of(s.npcs.begin()+2,s.npcs.end(),[](auto id){return id.empty();});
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
