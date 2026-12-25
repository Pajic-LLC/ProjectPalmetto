#pragma once
// Public synthetic fixture only. Not staged with any actual game.
#define palmetto_scene_spec palmetto_neutral_base_scene
#include <scene_bindings.hpp>
#undef palmetto_scene_spec
namespace synthetic_commerce {
using namespace palmetto;
inline constexpr std::array<std::string_view,3> proxy_names={
    "10000000-0000-4000-8000-000000000001","10000000-0000-4000-8000-000000000002","10000000-0000-4000-8000-000000000003"};
inline constexpr std::string_view vendor_name="10000000-0000-4000-8000-000000000004",surface_name="10000000-0000-4000-8000-000000000005";
struct Configuration {
    bool evidence=true,observer=true,evidence_unavailable=false,stale=false,stale_activation=false,garments=true,vendor=true,surface=false,cue=false,duplicate=false,wrong_proxy=false,wrong_role=false;
    UseTarget selected=UseTarget::none;
    PickupDomain domain=PickupDomain::none;
    wardrobe::ItemRef item{};
    WardrobeCommand command=WardrobeCommand::none;
    wardrobe::ItemRef command_item{};
};
inline Configuration config{};
struct Observed {
    bool enabled=false,red_enabled=false,presentation_verified=false,pickup=false,inventory=false;
    std::uint64_t activation=0,frame=0,count=0;
    std::array<wardrobe::ItemView,wardrobe::Wardrobe::item_capacity> items{};
    std::array<CostumeObservationRequest,8> requests{};
    red_roo::Snapshot red{};
    UseTarget use=UseTarget::none;
    red_roo::Receipt transaction{};
};
inline Observed observed{};
inline void witness(const CommerceSnapshot& snapshot) noexcept {
    observed.enabled=snapshot.enabled;observed.red_enabled=snapshot.red_roo_enabled;observed.presentation_verified=snapshot.presentation_verified;observed.frame=snapshot.frame;observed.activation=snapshot.activation;++observed.count;
    observed.items={};std::copy(snapshot.items.begin(),snapshot.items.end(),observed.items.begin());
    observed.requests=snapshot.costume_requests;observed.red=snapshot.drink;observed.use=snapshot.use;
    observed.pickup=snapshot.pickup_committed;observed.inventory=snapshot.inventory_committed;observed.transaction=snapshot.transaction;
}
inline bool present(const sdk::HostApi*,const CommerceSnapshot& snapshot,CommerceEvidence& out) noexcept {
    if(config.evidence_unavailable)return false;
    out.scene=snapshot.scene;out.activation=config.stale_activation?snapshot.activation-1:snapshot.activation;out.frame=config.stale?snapshot.frame-1:snapshot.frame;
    out.selected=config.selected;out.pickup_domain=config.domain;out.selected_garment=config.item;
    out.vendor=*parse_uuid(vendor_name);out.vendor_presented=config.vendor;
    out.drop_surface=*parse_uuid(surface_name);out.drop_surface_confirmed=config.surface;
    out.inventory_command=config.command;out.inventory_item=config.command_item;
    unsigned n=0;
    for(const auto& item:snapshot.items)if(item.location==wardrobe::Location::ground&&n<out.garments.size()){
        const auto k=static_cast<unsigned>(item.kind);
        out.garments[n++]={item.ref,*parse_uuid(config.wrong_proxy?vendor_name:proxy_names[k]),config.garments};
    }
    if(config.duplicate&&n&&n<out.garments.size())out.garments[n]=out.garments[0];
    if(config.cue)for(unsigned i=0;i<snapshot.costume_requests.size();++i){
        const auto& x=snapshot.costume_requests[i];
        if(x.reaction_sequence)out.costume_cues[i]={x.actor,x.reaction_sequence,true};
    }
    return true;
}
}
inline palmetto::SceneSpec palmetto_scene_spec() noexcept {
    using namespace synthetic_commerce;
    auto s=palmetto_neutral_base_scene();s.commerce.enabled=true;s.commerce.reviewed_roles=true;s.commerce.generation=101;
    s.commerce.npcs[0].kit={true,true,true};s.commerce.npcs[0].proxies=proxy_names;
    s.commerce.npcs[0].exposed_pose={true,77,"Synthetic Costume Cue",1.0,.2,.4};
    s.commerce.vendor=config.wrong_role?s.actor:vendor_name;
    s.commerce.drop_surface=surface_name;s.commerce.evidence=config.evidence?&present:nullptr;s.commerce.observer=config.observer?&witness:nullptr;
    return s;
}
