#pragma once
// Optional package-side adapter. Include only for content qualified against a
// VICE host offering the clip-contact ABI; no engine/vendored solver source.
#include <vice/runtime/module_api.hpp>
#include <algorithm>
#include <cmath>
#include <optional>
#if !defined(VICE_GAME_MODULE_HAS_CLIP_CONTACT_V1)
#error "Qualified tap contact requires a VICE SDK with the opt-in clip-contact ABI"
#endif
namespace palmetto::qualified_tap {
namespace api=vice::runtime::module;
inline constexpr api::EntityId source_rig{{0x89,0xf6,0x93,0x36,0x0a,0x8a,0x43,0x35,0x83,0xab,0x7c,0xa4,0x74,0xf8,0x81,0xd3}};
// Conservative inscribed cube measured from all 121 cooked, deformed poses.
// The release and the hands are intentionally not enabled by this profile.
inline api::ClipContactProfile recipe(){
    api::ClipContactProfile p{};p.rig=source_rig;p.clip=15;p.from_node=37;p.to_node=38;
    p.first_tick=0;p.end_tick=120;std::copy_n("Tail_Kick_Tap",14,p.clip_name);
    p.duration=1.;p.fraction=.6F;p.half_extent=.00874F;p.surface_clearance=.01515F;p.max_step=.3F;return p;
}
inline bool same(api::EntityId a,api::EntityId b)noexcept{return std::equal(a.bytes,a.bytes+16,b.bytes);}
struct Approach {float relative_x{},relative_z{},gap{};bool aligned=false;};
// Alignment, not hit confirmation. Cast along the original clip's measured
// planted-frame toe trajectory: an intervening object or wrong actor refuses
// this target. No body is forced to a marker, and this query cannot cause a
// hit. The solver independently qualifies the actual animated shape later.
inline std::optional<Approach> approach(api::Context& c,api::EntityId source,
        const api::CharacterSnapshot& actor,const api::EntitySnapshot& target)noexcept{
    if(actor.ground_state!=api::CharacterGroundState::grounded||!target.region||target.fidelity!=2)return {};
    const double dx=target.position[0]-actor.position[0],dz=target.position[2]-actor.position[2];
    const double distance=std::hypot(dx,dz);if(!std::isfinite(distance)||distance<=.1||distance>9)return {};
    const auto sx=float(dx/distance),sz=float(dz/distance);
    api::SolidRayQuery q{};q.region=target.region;q.excluded=source;q.direction={sx,0,sz};
    q.origin[0]=target.position[0]+.160535F*sz-sx*.6F;
    q.origin[1]=actor.position[1]+.658915F;
    q.origin[2]=target.position[2]-.160535F*sx-sz*.6F;q.max_distance=1.2F;
    api::SolidRaySnapshot hit{};
    if(c.raycast_solid(q,hit)!=api::Result::success||hit.hit!=1||!same(hit.entity,target.id)||
       !std::isfinite(hit.distance)||hit.distance<0||hit.distance>q.max_distance)return {};
    const auto gap=.648390F+.60F-hit.distance-.027F;
    if(gap<.56F||gap>1.02F)return {};
    return Approach{float(dx),float(dz),gap,distance<=gap+.01F};
}
class Port {
    api::EntityId source_{},target_{};unsigned slot_{};bool bound_=false;
public:
    // Single deliberately opted-in pair; do not associate existing crowd
    // capsules or arbitrary game target indices with this rig.
    bool start(api::Context& c,api::EntityId source,api::EntityId admitted_target,unsigned slot=0)noexcept{
        if(bound_||same(source,{})||same(admitted_target,{})||same(source,admitted_target))return false;
        if(c.bind_clip_contact(source,slot,recipe())!=api::Result::success)return false;
        source_=source;target_=admitted_target;slot_=slot;return bound_=true;
    }
    bool update(api::Context& c,api::EntityId actual_target,bool own_current_tap,
                bool focused,bool attached)const noexcept{
        if(!bound_)return false;
        if(!own_current_tap||!focused||attached||!same(target_,actual_target)){
            (void)c.cancel_clip_contact(source_);return false;
        }
        return c.request_clip_contact(source_,slot_,target_)==api::Result::success;
    }
};
}
