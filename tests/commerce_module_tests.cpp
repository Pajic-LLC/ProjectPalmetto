#include <palmetto/runtime_module.hpp>
#include "fixtures/commerce/scene_bindings.hpp"
#include "fixtures/commerce/palmetto_local_pad_provider.hpp"
#include <iostream>
#include <stdexcept>
#include <cstring>
#if defined(PALMETTO_TEST_SHARED_GAMEPAD)
#include "native_gamepad_feed.hpp"
#endif
using namespace palmetto;
using namespace synthetic_commerce;
using wardrobe::Location;
extern "C" bool vice_game_module_load(std::uint32_t,const sdk::HostApi*,sdk::ModuleApi*) noexcept;
#define CHECK(x) do {if(!(x))throw std::runtime_error(std::string(__func__)+":"+std::to_string(__LINE__)+" " #x);}while(false)
struct MockCommerceHost {
    sdk::HostApi api{};
#if defined(PALMETTO_TEST_SHARED_GAMEPAD)
    test_native_pad::Feed shared_pad{};
#endif
    SceneRoles roles=*resolve_roles(palmetto_scene_spec());
    std::array<sdk::EntitySnapshot,12> entities{};
    sdk::CharacterAttachmentSnapshot attachment{};
    bool rays=true,pose=false,bad_pose=false;
    unsigned attach_count=0,detach_count=0,jumps=0;
    float last_jump=0;
    MockCommerceHost(){
        api.context=this;
        const auto set=[&](unsigned n,sdk::EntityId id,unsigned flags,double x,double z){
            auto& e=entities[n];e.id=id;e.flags=flags;e.region=1;e.fidelity=2;e.position[0]=x;e.position[2]=z;
        };
        set(0,roles.environment,3,0,0);set(1,roles.spawn,1,0,0);set(2,roles.actor,5,0,0);
        set(3,roles.camera,1,0,-3);set(4,roles.vehicle,3,-2,0);set(5,roles.npcs[0],5,0,1.5);set(6,roles.npcs[1],5,3,3);
        for(unsigned k=0;k<3;++k)set(k+7,*parse_uuid(proxy_names[k]),1,.45+.2*k,0);
        set(10,*parse_uuid(vendor_name),3,0,.8);set(11,*parse_uuid(surface_name),1,0,.5);
        api.read_entity=[](void* p,sdk::EntityId id,sdk::EntitySnapshot* out) noexcept {
            auto& h=*static_cast<MockCommerceHost*>(p);
            for(auto& e:h.entities)if(vice_bridge::equal(id,e.id)){*out=e;return sdk::Result::success;}
            return sdk::Result::not_found;
        };
        api.read_character=[](void* p,sdk::EntityId id,sdk::CharacterSnapshot* out) noexcept {
            auto& h=*static_cast<MockCommerceHost*>(p);
            if(!vice_bridge::equal(id,h.roles.actor)&&!vice_bridge::equal(id,h.roles.npcs[0])&&!vice_bridge::equal(id,h.roles.npcs[1]))return sdk::Result::no_character;
            *out={};out->height=1.4F;out->radius=.3F;out->ground_state=vice_bridge::equal(id,h.roles.actor)&&h.attachment.attached?sdk::CharacterGroundState::unsupported:sdk::CharacterGroundState::grounded;
            return sdk::Result::success;
        };
        api.read_character_attachment=[](void* p,sdk::EntityId id,sdk::CharacterAttachmentSnapshot* out) noexcept {
            auto& h=*static_cast<MockCommerceHost*>(p);
            if(vice_bridge::equal(id,h.roles.actor)){*out=h.attachment;return sdk::Result::success;}
            if(vice_bridge::equal(id,h.roles.npcs[0])||vice_bridge::equal(id,h.roles.npcs[1])){*out={};return sdk::Result::success;}
            return sdk::Result::no_character;
        };
        api.control_character=[](void* p,sdk::EntityId id,sdk::Vector3,float jump) noexcept {
            auto& h=*static_cast<MockCommerceHost*>(p);
            if(vice_bridge::equal(id,h.roles.actor)){
                if(h.attachment.attached)return sdk::Result::attached;
                if(jump>0){++h.jumps;h.last_jump=jump;}
            }
            return sdk::Result::success;
        };
        api.read_vehicle=[](void* p,sdk::EntityId id,sdk::VehicleSnapshot* out) noexcept {
            auto& h=*static_cast<MockCommerceHost*>(p);if(!vice_bridge::equal(id,h.roles.vehicle))return sdk::Result::no_vehicle;*out=sdk::VehicleSnapshot{};return sdk::Result::success;
        };
        api.control_vehicle=[](void*,sdk::EntityId,float,float,float) noexcept {return sdk::Result::success;};
        api.attach_character=[](void* p,sdk::EntityId actor,sdk::EntityId car,sdk::Vector3,float) noexcept {
            auto& h=*static_cast<MockCommerceHost*>(p);
            if(!vice_bridge::equal(actor,h.roles.actor)||!vice_bridge::equal(car,h.roles.vehicle))return sdk::Result::invalid_argument;
            h.attachment.attached=1;h.attachment.carrier=car;++h.attach_count;return sdk::Result::success;
        };
        api.detach_character=[](void* p,sdk::EntityId actor,sdk::Vector3,float,float) noexcept {
            auto& h=*static_cast<MockCommerceHost*>(p);if(!vice_bridge::equal(actor,h.roles.actor))return sdk::Result::invalid_argument;
            h.attachment={};++h.detach_count;return sdk::Result::success;
        };
        api.read_camera_pose=[](void*,sdk::EntityId,sdk::CameraPose* out) noexcept {*out={};return sdk::Result::success;};
        api.set_camera_pose=[](void*,sdk::EntityId,const sdk::CameraPose*) noexcept {return sdk::Result::success;};
        api.read_animation=[](void* p,sdk::EntityId id,sdk::AnimationSnapshot* out) noexcept {
            auto& h=*static_cast<MockCommerceHost*>(p);
            if(!h.pose||!vice_bridge::equal(id,h.roles.npcs[0]))return sdk::Result::no_animation;
            *out={};out->clip=77;out->duration=1;out->playing=1;out->node_count=3;out->part_count=1;
            out->time=h.bad_pose?.8:.3;std::memcpy(out->clip_name,"Synthetic Costume Cue",22);return sdk::Result::success;
        };
        api.raycast_solid=[](void* p,const sdk::SolidRayQuery*,sdk::SolidRaySnapshot* out) noexcept {
            auto& h=*static_cast<MockCommerceHost*>(p);*out={};return h.rays?sdk::Result::success:sdk::Result::unavailable;
        };
    }
};
struct Module {
    MockCommerceHost h;sdk::ModuleApi api{};bool live=false;
    Module(){CHECK(vice_game_module_load(sdk::abi_version,&h.api,&api));}
    ~Module(){if(live)api.stop(api.state,&h.api);if(api.state)api.destroy(api.state);}
    bool start(){live=api.start(api.state,&h.api);return live;}
    void tick(double dt=fixed_tick){api.update(api.state,&h.api,dt);}
    void key(sdk::Key key,bool held,bool repeat=false){
        sdk::Event e{};e.kind=sdk::EventKind::key;e.code=static_cast<std::uint32_t>(key);e.flags=(held?1U:0U)|(repeat?2U:0U);
        api.event(api.state,&h.api,&e);
    }
    void focus(bool active){sdk::Event e{};e.kind=sdk::EventKind::window_focus_changed;e.flags=active?1U:0U;api.event(api.state,&h.api,&e);}
    void tap_x(){key(sdk::Key::x,true);tick();key(sdk::Key::x,false);tick();}
};
static void reset(){config={};observed={};pad={};}
static unsigned items_at(Location where){
    unsigned n=0;for(const auto& i:observed.items)if(i.location==where)++n;return n;
}
static wardrobe::ItemRef item_at(Location where,wardrobe::Kind kind){
    for(const auto& i:observed.items)if(i.location==where&&i.kind==kind)return i.ref;
    return {};
}
static void box(Module& m){
    m.key(sdk::Key::f,true);m.key(sdk::Key::b,true);
    for(unsigned n=0;n<12;++n)m.tick();
    m.key(sdk::Key::b,false);m.key(sdk::Key::f,false);m.tick();
}
static void charge_until_drop(Module& m){
    m.key(sdk::Key::f,true);m.key(sdk::Key::space,true);
    for(unsigned n=0;n<100;++n)m.tick();
    m.key(sdk::Key::space,false);
    for(unsigned n=0;n<40&&items_at(Location::ground)<2;++n)m.tick();
    CHECK(items_at(Location::ground)==2);
}
void test_real_accepted_box_pickup_equip_keep_and_drop(){
    reset();config.vendor=false;Module m;CHECK(m.start()&&observed.enabled&&items_at(Location::npc)==3);
    box(m);CHECK(items_at(Location::ground)==1&&item_at(Location::ground,wardrobe::Kind::sunglasses).id);
    config.selected=UseTarget::pickup;m.tick();m.tap_x();
    CHECK(items_at(Location::pouch)==1&&items_at(Location::ground)==0);
    const auto collected=item_at(Location::pouch,wardrobe::Kind::sunglasses);config.command=WardrobeCommand::equip;config.command_item=collected;m.tick();
    CHECK(observed.inventory&&items_at(Location::equipped)==1&&items_at(Location::pouch)==0);
    const auto worn=item_at(Location::equipped,wardrobe::Kind::sunglasses);
    config.command=WardrobeCommand::drop;config.command_item=worn;m.tick();CHECK(!observed.inventory&&items_at(Location::equipped)==1);
    config.surface=true;m.tick();CHECK(observed.inventory&&items_at(Location::ground)==1);
    config.command=WardrobeCommand::none;config.item=collected; // stale revision must not collect again
    m.tick();m.tap_x();CHECK(items_at(Location::ground)==1);
    config.item={};m.tick();m.tap_x();CHECK(items_at(Location::pouch)==1&&items_at(Location::ground)==0);
}
void test_strong_shirt_needs_next_current_reviewed_pose(){
    reset();config.vendor=false;config.cue=true;Module m;CHECK(m.start());m.h.pose=true;
    charge_until_drop(m); // proof read before actual accepted event cannot expose shirt yet
    CHECK(items_at(Location::npc)==1);
    m.tick();CHECK(items_at(Location::ground)==3&&item_at(Location::ground,wardrobe::Kind::hawaiian_shirt).id);
    for(unsigned n=0;n<50;++n){m.tick();}
    CHECK(items_at(Location::ground)==3);
}
void test_costume_missing_invalid_or_late_never_exposes(){
    for(unsigned why=0;why<4;++why){
        reset();config.vendor=false;config.cue=why!=1;Module m;CHECK(m.start());
        m.h.pose=why!=0;m.h.bad_pose=why==2;
        if(why==3)config.cue=false;
        charge_until_drop(m);
        for(unsigned n=0;n<22;++n)m.tick();
        config.cue=true;m.h.pose=true;m.h.bad_pose=false;m.tick();
        CHECK(items_at(Location::ground)==2&&items_at(Location::npc)==1);
    }
}
void test_costume_focus_cancel_and_stop_state(){
    reset();config.vendor=false;Module m;CHECK(m.start());m.h.pose=true;
    charge_until_drop(m);config.cue=true;m.focus(false);m.focus(true);m.tick();
    CHECK(items_at(Location::ground)==2&&items_at(Location::npc)==1);
    m.api.stop(m.api.state,&m.h.api);m.live=false;
    CHECK(!observed.enabled&&!observed.activation&&items_at(Location::ground)==0);
    CHECK(!m.start()); // explicit activation generation cannot be replayed in same module
}
void test_vendor_purchase_drink_boost_real_movement(){
    reset();config.selected=UseTarget::vending_purchase;Module m;CHECK(m.start());m.tick();
    m.key(sdk::Key::x,true);m.tick();CHECK(observed.transaction.outcome==red_roo::Outcome::purchased&&observed.red.has_can&&observed.red.cash_cents==900);
    m.key(sdk::Key::x,true,true);m.tick();CHECK(observed.red.cash_cents==900);
    config.selected=UseTarget::red_roo_drink;m.tick();CHECK(observed.red.has_can&&!observed.red.active());
    m.key(sdk::Key::x,false);m.tick();m.key(sdk::Key::x,true);m.tick();
    CHECK(observed.transaction.outcome==red_roo::Outcome::drank&&!observed.red.has_can&&observed.red.remaining_ticks==red_roo::duration_ticks);
    config.vendor=false;m.tick(); // rig40: X beside the vendor buys again, so step the vendor away before the hop
    m.key(sdk::Key::x,false);m.tick();m.key(sdk::Key::x,true);m.tick(); // rig40: X is hop/use
    CHECK(m.h.jumps==1&&m.h.last_jump>4.1F&&m.h.last_jump<4.8F);
}
void test_stale_proof_vendor_region_ray_and_resume(){
    reset();config.selected=UseTarget::vending_purchase;Module m;CHECK(m.start());m.tick();
    config.stale=true;m.tap_x();CHECK(observed.red.cash_cents==1200);config.stale=false;m.tick();
    config.stale_activation=true;m.tap_x();CHECK(observed.red.cash_cents==1200);config.stale_activation=false;m.tick();
    m.h.entities[10].region=2;m.tap_x();CHECK(observed.red.cash_cents==1200);m.h.entities[10].region=1;
    m.h.rays=false;m.tap_x();CHECK(observed.red.cash_cents==1200);m.h.rays=true;
    m.tick();m.tap_x();CHECK(observed.red.cash_cents==900);
}
void test_ambiguous_single_grant_wrong_domain_and_held_retarget(){
    reset();Module m;CHECK(m.start());box(m);CHECK(items_at(Location::ground)==1);
    config.selected=UseTarget::none;m.tick();m.key(sdk::Key::x,true);m.tick();
    CHECK(observed.use==UseTarget::none&&items_at(Location::ground)==1&&observed.red.cash_cents==1200);
    config.selected=UseTarget::pickup;m.tick();CHECK(items_at(Location::ground)==1);
    m.key(sdk::Key::x,false);m.tick();config.domain=PickupDomain::pinna;
    m.tap_x();CHECK(items_at(Location::ground)==1&&observed.red.cash_cents==1200);
    config.domain=PickupDomain::wardrobe;config.selected=UseTarget::vending_purchase;
    m.tap_x();CHECK(items_at(Location::ground)==1&&observed.red.cash_cents==1200);
    config.selected=UseTarget::pickup;m.tick();m.tap_x();
    CHECK(items_at(Location::pouch)==1&&observed.red.cash_cents==1200);
}
void test_proxy_evidence_duplicates_and_no_provider(){
    reset();config.vendor=false;config.selected=UseTarget::pickup;Module m;CHECK(m.start());box(m);
    config.duplicate=true;m.tap_x();CHECK(items_at(Location::ground)==1);
    config.duplicate=false;config.wrong_proxy=true;m.tap_x();CHECK(items_at(Location::ground)==1);
    config.wrong_proxy=false;config.garments=false;m.tap_x();CHECK(items_at(Location::ground)==1);
    config.garments=true;m.tick();m.tap_x();CHECK(items_at(Location::pouch)==1);
    reset();config.evidence_unavailable=true;Module no_proof;CHECK(no_proof.start());box(no_proof);no_proof.tap_x();
    CHECK(!observed.presentation_verified&&items_at(Location::ground)==1&&items_at(Location::pouch)==0&&observed.red.cash_cents==1200);
}
void test_y_vehicle_priority_and_focus_rearm(){
    reset();config.selected=UseTarget::vending_purchase;Module m;CHECK(m.start());m.tick();
    m.key(sdk::Key::e,true);m.key(sdk::Key::x,true);m.tick();CHECK(m.h.attach_count==1&&observed.red.cash_cents==1200);
    m.key(sdk::Key::e,false);m.tick();m.key(sdk::Key::e,true);m.tick();CHECK(m.h.detach_count==1);
    m.key(sdk::Key::e,false);m.tick();CHECK(observed.red.cash_cents==1200);
    m.key(sdk::Key::x,false);m.tick();m.focus(false);m.key(sdk::Key::x,true);m.tick();m.focus(true);
    m.key(sdk::Key::x,true);m.tick();CHECK(observed.red.cash_cents==1200);
    m.key(sdk::Key::x,false);m.tick();m.tap_x();CHECK(observed.red.cash_cents==900);
}
void test_keyboard_fast_tap_and_bad_tick(){
    reset();config.selected=UseTarget::vending_purchase;Module m;CHECK(m.start());m.tick();
    m.key(sdk::Key::x,true);m.key(sdk::Key::x,false);m.tick(.03);CHECK(observed.red.cash_cents==1200);
    m.tick();m.key(sdk::Key::x,true);m.key(sdk::Key::x,false);m.tick();CHECK(observed.red.cash_cents==900);
}
void test_explicit_pad_use_capability_only(){
    reset();config.selected=UseTarget::vending_purchase;Module m;CHECK(m.start());pad.connected=true;
    m.tick();m.tick();pad.use_x_held=true;m.tick();CHECK(observed.red.cash_cents==1200);
    pad.use_x_available=true;m.tick();CHECK(observed.red.cash_cents==1200);
    pad.use_x_held=false;m.tick();pad.use_x_held=true;m.tick();CHECK(observed.red.cash_cents==900);
}
void test_role_conflict_rejected_and_missing_role(){
    reset();config.wrong_role=true;Module bad;CHECK(!bad.start());
    reset();Module missing;missing.h.entities[7].region=2;CHECK(!missing.start());
    reset();config.evidence=false;Module no_evidence;CHECK(!no_evidence.start()&&!observed.enabled);
    reset();config.observer=false;Module no_observer;CHECK(!no_observer.start()&&!observed.enabled);
    reset();MockCommerceHost host;sdk::Context context(&host.api);
    auto empty=palmetto_scene_spec();empty.commerce.npcs={};empty.commerce.vendor={};empty.commerce.drop_surface={};
    CommercePort port;CHECK(!port.start(context,empty,*resolve_roles(empty)));
    auto movement=palmetto_scene_spec();movement.disable_interactions=true;movement.neutral_fixture=false;
    CHECK(!port.start(context,movement,*resolve_roles(movement)));
}
#if defined(PALMETTO_TEST_SHARED_GAMEPAD)
void test_shared_native_x_uses_only_one_actual_context_grant(){
    reset();config.selected=UseTarget::vending_purchase;Module m;
    test_native_pad::subscribe(m.h);CHECK(m.start());
    const auto tick=[&](std::uint32_t b){m.h.shared_pad.next(b);m.tick();};
    tick(0);tick(0);m.h.shared_pad.tap(PadEdge::x);m.tick();
    CHECK(observed.transaction.outcome==red_roo::Outcome::purchased&&observed.red.cash_cents==900&&observed.red.has_can);
    tick(0);config.selected=UseTarget::red_roo_drink;
    tick(pad_edge(PadEdge::x));CHECK(observed.transaction.outcome==red_roo::Outcome::drank&&observed.red.active());
    for(unsigned n=0;n<10;++n)tick(pad_edge(PadEdge::x));
    CHECK(observed.red.cash_cents==900&&!observed.red.has_can);
    tick(0);
    config.selected=UseTarget::vending_purchase;
    tick(pad_edge(PadEdge::x)|pad_edge(PadEdge::y));
    CHECK(m.h.attach_count==1&&observed.red.cash_cents==900&&observed.use==UseTarget::none);
    tick(0);tick(pad_edge(PadEdge::y));CHECK(m.h.detach_count==1);
    tick(0);m.focus(false);m.h.shared_pad.sample.focused=0;tick(pad_edge(PadEdge::x));
    m.focus(true);m.h.shared_pad.sample.focused=1;
    tick(pad_edge(PadEdge::x));CHECK(observed.red.cash_cents==900);
    tick(0);tick(0);m.h.shared_pad.tap(PadEdge::x);m.tick();
    CHECK(observed.red.cash_cents==600&&observed.red.has_can);
}
#endif
int main(){
    const std::array tests={test_real_accepted_box_pickup_equip_keep_and_drop,test_strong_shirt_needs_next_current_reviewed_pose,
        test_costume_missing_invalid_or_late_never_exposes,test_costume_focus_cancel_and_stop_state,test_vendor_purchase_drink_boost_real_movement,
        test_stale_proof_vendor_region_ray_and_resume,test_ambiguous_single_grant_wrong_domain_and_held_retarget,
        test_proxy_evidence_duplicates_and_no_provider,test_y_vehicle_priority_and_focus_rearm,
        test_keyboard_fast_tap_and_bad_tick,
#if defined(PALMETTO_TEST_SHARED_GAMEPAD)
        test_shared_native_x_uses_only_one_actual_context_grant,
#else
        test_explicit_pad_use_capability_only,
#endif
        test_role_conflict_rejected_and_missing_role};
    unsigned n=0;for(auto t:tests){try{t();++n;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
    std::cout<<n<<" exported module commerce binding cases passed (synthetic role/presentation host; no native world or visuals)\n";
}
