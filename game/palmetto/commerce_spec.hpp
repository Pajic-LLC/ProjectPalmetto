#pragma once
#include "wardrobe.hpp"
#include "red_roo.hpp"
#include <vice/runtime/module_api.hpp>
#include <array>
#include <span>
#include <string_view>

namespace palmetto {
namespace sdk=vice::runtime::module;
enum class PickupDomain : std::uint8_t {none,wardrobe,pinna}; // Pinna is reserved, not implemented here
enum class WardrobeCommand : std::uint8_t {none,equip,unequip,drop};
struct CostumeObservationRequest {wardrobe::ActorRef actor{};std::uint64_t reaction_sequence=0;};
struct CommerceSnapshot {
    bool enabled=false,red_roo_enabled=false,presentation_verified=false;
    std::uint64_t scene=0,activation=0,frame=0;
    // Lifetime: current synchronous callback only. Never retain or mutate.
    std::span<const wardrobe::ItemView> items{};
    red_roo::Snapshot drink{};
    std::array<CostumeObservationRequest,8> costume_requests{};
    UseTarget use=UseTarget::none;
    PickupDomain pickup_domain=PickupDomain::none;
    bool pickup_committed=false,inventory_committed=false;
    red_roo::Receipt transaction{};
};
struct PresentedGarment {
    wardrobe::ItemRef item{};
    sdk::EntityId proxy{};
    bool actually_presented=false;
};
struct PresentedCostumeCue {wardrobe::ActorRef actor{};std::uint64_t reaction_sequence=0;bool actually_exposed=false;};
struct CommerceEvidence {
    // Exact current module activation + fixed-update ordinal. No saved,
    // synthetic production, or stale presentation observation is accepted.
    std::uint64_t scene=0,activation=0,frame=0;
    std::array<PresentedGarment,8> garments{};
    std::array<PresentedCostumeCue,8> costume_cues{};
    sdk::EntityId vendor{},drop_surface{};
    bool vendor_presented=false,drop_surface_confirmed=false;
    UseTarget selected=UseTarget::none;
    PickupDomain pickup_domain=PickupDomain::none;
    wardrobe::ItemRef selected_garment{};
    WardrobeCommand inventory_command=WardrobeCommand::none;
    wardrobe::ItemRef inventory_item{};
};
using CommerceEvidenceProvider=bool(*)(const sdk::HostApi*,const CommerceSnapshot&,CommerceEvidence&) noexcept;
using CommerceObserver=void(*)(const CommerceSnapshot&) noexcept;
struct CostumePoseSpec {
    bool reviewed=false;
    std::uint32_t clip=0;
    std::string_view name{};
    double duration=0,marker_begin=0,marker_end=0;
};
struct CommerceNpcSpec {
    wardrobe::WardrobeSet kit{false,false,false};
    std::array<std::string_view,3> proxies{}; // hat, glasses, shirt
    CostumePoseSpec exposed_pose{};
};
struct CommerceSpec {
    // Deliberately off in ordinary and movement-only scene bindings. An owner
    // local adapter must review actual authored roles and fresh activation ID.
    bool enabled=false,reviewed_roles=false;
    std::uint64_t generation=0;
    std::array<CommerceNpcSpec,8> npcs{};
    std::string_view vendor{},drop_surface{};
    CommerceEvidenceProvider evidence=nullptr; // actual presentation adapter, not SDK ABI
    CommerceObserver observer=nullptr; // typed read-only UI/asset seam
};
} // namespace palmetto
