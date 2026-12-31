#include <palmetto/runtime_module.hpp>
#include "../game/scene_bindings.hpp"
#include <iostream>
#include <stdexcept>
#include <string>
#include <array>
#if defined(PALMETTO_TEST_SHARED_GAMEPAD)
#include "native_gamepad_feed.hpp"
#endif
using namespace palmetto;
extern "C" bool vice_game_module_load(std::uint32_t,const sdk::HostApi*,sdk::ModuleApi*) noexcept;
#define CHECK(x) do {if(!(x))throw std::runtime_error(std::string(__func__)+":"+std::to_string(__LINE__)+" " #x);}while(false)
struct MockHost {
    sdk::HostApi api{};
#if defined(PALMETTO_TEST_SHARED_GAMEPAD)
    test_native_pad::Feed shared_pad{};
#endif
    SceneRoles roles=*resolve_roles(palmetto_scene_spec());
    std::array<sdk::EntitySnapshot,7> objects{};sdk::CharacterAttachmentSnapshot attachment{};sdk::VehicleSnapshot vehicle{};
    bool attach_ok=true,attach_wrong_carrier=false,detach_ok=false,ray_ok=true,entity_bad=false,has_rig=false,npc_grounded=true,npc_attached=false;
    float actor_height=1.5F,actor_radius=.31F;
    unsigned player_commands=0,positive_jumps=0,drive_commands=0,brake_commands=0,attach_calls=0,detach_calls=0,camera_calls=0,first_person_calls=0;
    unsigned npc_nonzero[2]{};float npc_last_motion[2]{};unsigned npc_zero[2]{};std::string hint;std::uint64_t ticks=29;float last_throttle=0,last_steering=0,last_brake=0; sdk::Vector3 last_player{};sdk::CameraPose last_camera{};
    std::array<unsigned,3> lamp_bits{};unsigned lamp_writes=0;bool has_lamps=true,drive_ok=true;
    MockHost(){
        api.context=this;
        const auto set=[&](unsigned n,sdk::EntityId id,std::uint32_t flags,double x,double z){auto& e=objects[n];e.id=id;e.flags=flags;e.region=1;e.fidelity=2;e.position[0]=x;e.position[2]=z;};
        set(0,roles.environment,3,0,0);set(1,roles.spawn,1,0,0);set(2,roles.actor,5,0,0);set(3,roles.camera,1,0,-4);
        set(4,roles.vehicle,3,-2,0);set(5,roles.npcs[0],5,0,1.5);set(6,roles.npcs[1],5,2,3.4);
        api.log=[](void* p,sdk::LogLevel,const char* message) noexcept {try{static_cast<MockHost*>(p)->hint=message;}catch(...) {}};
        api.read_entity=[](void* p,sdk::EntityId id,sdk::EntitySnapshot* out) noexcept {
            auto& h=*static_cast<MockHost*>(p);for(auto& e:h.objects)if(vice_bridge::equal(e.id,id)){*out=e;if(h.entity_bad)out->size=1;return sdk::Result::success;}
            return sdk::Result::not_found;};
        api.read_character=[](void* p,sdk::EntityId id,sdk::CharacterSnapshot* out) noexcept {
            auto& h=*static_cast<MockHost*>(p);if(!vice_bridge::equal(id,h.roles.actor)&&!vice_bridge::equal(id,h.roles.npcs[0])&&!vice_bridge::equal(id,h.roles.npcs[1]))return sdk::Result::no_character;
            *out={};out->height=vice_bridge::equal(id,h.roles.actor)?h.actor_height:1.4F;out->radius=vice_bridge::equal(id,h.roles.actor)?h.actor_radius:.29F;out->ground_state=(vice_bridge::equal(id,h.roles.actor)&&h.attachment.attached)||(!h.npc_grounded&&vice_bridge::equal(id,h.roles.npcs[0]))?sdk::CharacterGroundState::unsupported:sdk::CharacterGroundState::grounded;return sdk::Result::success;};
        api.read_character_attachment=[](void* p,sdk::EntityId id,sdk::CharacterAttachmentSnapshot* out) noexcept {
            auto& h=*static_cast<MockHost*>(p);if(vice_bridge::equal(id,h.roles.actor)){*out=h.attachment;return sdk::Result::success;}
            if(vice_bridge::equal(id,h.roles.npcs[0])||vice_bridge::equal(id,h.roles.npcs[1])){*out={};if(h.npc_attached&&vice_bridge::equal(id,h.roles.npcs[0])){out->attached=1;out->carrier=h.roles.vehicle;}return sdk::Result::success;}return sdk::Result::no_character;};
        api.control_character=[](void* p,sdk::EntityId id,sdk::Vector3 v,float jump) noexcept {
            auto& h=*static_cast<MockHost*>(p);if(vice_bridge::equal(id,h.roles.actor)){++h.player_commands;h.last_player=v;if(jump>0)++h.positive_jumps;return h.attachment.attached?sdk::Result::attached:sdk::Result::success;}
            for(unsigned i=0;i<2;++i)if(vice_bridge::equal(id,h.roles.npcs[i])){h.npc_last_motion[i]=std::hypot(v.x,v.z);if(h.npc_last_motion[i]>0)++h.npc_nonzero[i];else ++h.npc_zero[i];return sdk::Result::success;}
            return sdk::Result::no_character;};
        api.read_vehicle=[](void* p,sdk::EntityId id,sdk::VehicleSnapshot* out) noexcept {
            auto& h=*static_cast<MockHost*>(p);if(!vice_bridge::equal(id,h.roles.vehicle))return sdk::Result::no_vehicle;*out=h.vehicle;return sdk::Result::success;};
        api.control_vehicle=[](void* p,sdk::EntityId id,float t,float steer,float b) noexcept {
            auto& h=*static_cast<MockHost*>(p);if(!vice_bridge::equal(id,h.roles.vehicle))return sdk::Result::no_vehicle;
            if(!h.drive_ok)return sdk::Result::blocked;
            ++h.drive_commands;if(b==1)++h.brake_commands;h.last_throttle=t;h.last_steering=steer;h.last_brake=b;return sdk::Result::success;};
        api.attach_character=[](void* p,sdk::EntityId actor,sdk::EntityId carrier,sdk::Vector3,float) noexcept {
            auto& h=*static_cast<MockHost*>(p);if(!vice_bridge::equal(actor,h.roles.actor)||!vice_bridge::equal(carrier,h.roles.vehicle))return sdk::Result::invalid_argument;
            ++h.attach_calls;if(!h.attach_ok)return sdk::Result::blocked;h.attachment.attached=1;h.attachment.carrier=h.attach_wrong_carrier?h.roles.environment:carrier;return sdk::Result::success;};
        api.detach_character=[](void* p,sdk::EntityId actor,sdk::Vector3,float,float) noexcept {
            auto& h=*static_cast<MockHost*>(p);if(!vice_bridge::equal(actor,h.roles.actor))return sdk::Result::invalid_argument;
            ++h.detach_calls;if(!h.detach_ok)return sdk::Result::blocked;h.attachment={};return sdk::Result::success;};
        api.read_animation=[](void* p,sdk::EntityId id,sdk::AnimationSnapshot* out) noexcept {
            auto& h=*static_cast<MockHost*>(p);if(!vice_bridge::equal(id,h.roles.actor)||!h.has_rig)return sdk::Result::no_animation;
            *out={};out->clip=3;out->duration=3;out->node_count=42;out->part_count=1;std::memcpy(out->clip_name,"Idle",5);return sdk::Result::success;};
        api.read_camera_pose=[](void* p,sdk::EntityId id,sdk::CameraPose* out) noexcept {
            auto& h=*static_cast<MockHost*>(p);if(!vice_bridge::equal(id,h.roles.camera))return sdk::Result::no_camera;*out={};return sdk::Result::success;};
        api.set_camera_pose=[](void* p,sdk::EntityId id,const sdk::CameraPose* pose) noexcept {
            auto& h=*static_cast<MockHost*>(p);if(!vice_bridge::equal(id,h.roles.camera)||!pose)return sdk::Result::no_camera;
            ++h.camera_calls;h.last_camera=*pose;return sdk::Result::success;};
        api.raycast_solid=[](void* p,const sdk::SolidRayQuery*,sdk::SolidRaySnapshot* out) noexcept {
            auto& h=*static_cast<MockHost*>(p);*out={};return h.ray_ok?sdk::Result::success:sdk::Result::unavailable;};
        api.read_world_clock=[](void* p,sdk::WorldClockSnapshot* out) noexcept {auto& h=*static_cast<MockHost*>(p);*out={};out->ticks=h.ticks;return sdk::Result::success;};
        api.request_local_first_person=[](void* p,const sdk::LocalFirstPersonRequest* req) noexcept {
            auto& h=*static_cast<MockHost*>(p);if(req->world_ticks!=h.ticks||!vice_bridge::equal(req->actor,h.roles.actor)||!vice_bridge::equal(req->camera,h.roles.camera))return sdk::Result::invalid_argument;
            ++h.first_person_calls;return sdk::Result::success;};
    }
};
struct Module {
    MockHost h;sdk::ModuleApi module{};bool live=false;
    Module(){CHECK(vice_game_module_load(sdk::abi_version,&h.api,&module));CHECK(module.start&&module.update&&module.stop&&module.destroy);}
    ~Module(){if(live)module.stop(module.state,&h.api);if(module.state)module.destroy(module.state);}
    void start(){live=module.start(module.state,&h.api);CHECK(live);}
    void key(sdk::Key key,bool pressed,bool repeat=false){sdk::Event e{};e.kind=sdk::EventKind::key;e.code=static_cast<std::uint32_t>(key);e.flags=(pressed?1U:0U)|(repeat?2U:0U);module.event(module.state,&h.api,&e);}
    void focus(bool value){sdk::Event e{};e.kind=sdk::EventKind::window_focus_changed;e.flags=value?1U:0U;module.event(module.state,&h.api,&e);}
    void tick(double delta=fixed_tick){module.update(module.state,&h.api,delta);}
};
void test_role_parser_and_start_gate(){
    CHECK(parse_uuid("a2cdfdf3-6cd6-5b14-ab10-0b71f185f61d"));CHECK(!parse_uuid("A2cdfdf3-6cd6-5b14-ab10-0b71f185f61d"));CHECK(!parse_uuid("00000000-0000-0000-0000-000000000000"));
    auto spec=palmetto_scene_spec();spec.camera=spec.actor;CHECK(!resolve_roles(spec));
    Module m;m.h.entity_bad=true;CHECK(!m.module.start(m.module.state,&m.h.api));
    sdk::ModuleApi invalid{};CHECK(!vice_game_module_load(888,&m.h.api,&invalid));
    auto rig=palmetto_scene_spec();const std::array clips={NamedClip{"Idle",1,1},NamedClip{"Hop",2,1},NamedClip{"Hop_Fast",3,1},NamedClip{"Lean_Back",4,1},NamedClip{"Tail_Kick",5,1},NamedClip{"Box",6,1}};
    rig.cooked_rig=clips;m.h.entity_bad=false;RuntimeModule no_timing(rig);CHECK(!no_timing.start(&m.h.api));
}
void test_keyboard_hop_and_wrong_tick(){
    Module m;m.start();m.key(sdk::Key::x,true);m.tick(0.03);CHECK(m.h.positive_jumps==0&&m.h.camera_calls==0);
    m.tick();CHECK(m.h.positive_jumps==0);m.key(sdk::Key::x,false);m.key(sdk::Key::x,true);m.tick();CHECK(m.h.positive_jumps==1);
    m.key(sdk::Key::space,true,true);m.tick();CHECK(m.h.positive_jumps==1);
}
void test_actual_keyboard_charge_and_one_neighbor(){
    Module m;m.start();m.key(sdk::Key::f,true);m.key(sdk::Key::space,true);m.tick();
    CHECK(m.h.hint.find("charge held")!=std::string::npos&&m.h.positive_jumps==0);
    for(unsigned i=0;i<120;++i){m.tick();}
    CHECK(m.h.npc_nonzero[0]==0&&m.h.npc_nonzero[1]==0);
    m.key(sdk::Key::space,false);for(unsigned i=0;i<15;++i)m.tick();
    CHECK(m.h.npc_nonzero[0]>0&&m.h.npc_nonzero[1]==0&&m.h.positive_jumps==0);
}
void test_focus_loss_cancels_charge(){
    Module m;m.start();m.key(sdk::Key::f,true);m.key(sdk::Key::space,true);m.tick();m.focus(false);m.tick();m.focus(true);
    m.key(sdk::Key::space,false);for(unsigned i=0;i<50;++i){m.tick();}
    CHECK(m.h.npc_nonzero[0]==0&&m.h.positive_jumps==0);
}
void test_vehicle_authority_and_neutral(){
    Module m;m.start();m.key(sdk::Key::e,true);m.tick();CHECK(m.h.attach_calls==1&&m.h.attachment.attached);
    m.key(sdk::Key::e,false);m.key(sdk::Key::w,true);m.tick();CHECK(m.h.last_throttle==1);
    m.key(sdk::Key::e,true);m.tick();CHECK(m.h.detach_calls==1&&m.h.attachment.attached&&m.h.brake_commands>0);
    const auto brakes=m.h.brake_commands;m.focus(false);CHECK(m.h.brake_commands>brakes);
}
void test_postmutation_unrelated_carrier_not_camera_or_radio(){
    Module m;m.start();m.h.attach_wrong_carrier=true;
    m.key(sdk::Key::e,true);m.tick();
    CHECK(m.h.attach_calls==1&&m.h.attachment.attached&&m.h.camera_calls==0&&m.h.drive_commands==0);
    const auto cameras=m.h.camera_calls;m.tick();CHECK(m.h.camera_calls==cameras&&m.h.drive_commands==0);
}
void test_camera_toggle_and_actual_world_tick(){
    Module m;m.start();m.tick();CHECK(m.h.camera_calls==1&&m.h.first_person_calls==0);
    m.key(sdk::Key::c,true);m.tick();CHECK(m.h.first_person_calls==1);
    m.key(sdk::Key::c,false);m.key(sdk::Key::c,true);m.tick();CHECK(m.h.first_person_calls==1);
    m.h.ray_ok=false;const auto cameras=m.h.camera_calls;m.tick();CHECK(m.h.camera_calls==cameras);
}
static PadSample sample{};
static PadSample synthetic_provider() noexcept {return sample;}
void test_external_provider_capability_and_disconnect(){
    MockHost h;RuntimeModule runtime(palmetto_scene_spec(),&synthetic_provider);CHECK(runtime.start(&h.api));
    sample={};sample.connected=true;runtime.update(&h.api,fixed_tick);sample.use_x_available=true;sample.use_x_held=true;sample.radio_off=true;runtime.update(&h.api,fixed_tick);CHECK(h.positive_jumps==1); // rig40: controller X hops
    sample.connected=false;runtime.update(&h.api,fixed_tick);CHECK(h.positive_jumps==1);sample.connected=true;runtime.update(&h.api,fixed_tick);CHECK(h.positive_jumps==1);
    runtime.stop(&h.api);
}
SceneSpec real_spec(bool enabled){
    static const std::array catalog={NamedClip{"Idle",3,3},NamedClip{"Hop",1,.6},NamedClip{"Hop_Fast",2,.467},NamedClip{"Lean_Back",9,3},NamedClip{"Tail_Kick",5,2.5},NamedClip{"Box",0,2.8},
      NamedClip{"Tail_Kick_Anticipate_Low",12,.25},NamedClip{"Tail_Kick_Anticipate_Full",13,.25},NamedClip{"Tail_Kick_Tap",15,1.0},NamedClip{"Tail_Kick_Release",16,1.12},NamedClip{"Box_Quick",17,.74}};
    auto spec=palmetto_scene_spec();spec.neutral_fixture=false;spec.reviewed_rig_geometry=true;spec.reviewed_static_charge_pair=true;spec.cooked_rig=catalog;
    StrikeParameters t;t.tap={50,69,120};t.kick={30,103,134};t.punch_windup=28;t.punch_recovery=60;t.punch_cooldown=89;spec.inspected_timing=t;
    if(enabled){InteractionProfile p{};p.reviewed_geometry=true;p.radius=1.25F;p.vertical=.15F;p.window={true,.8F,.22F,.25F};p.actor={1.5F,.31F};p.npcs[0]=p.npcs[1]={1.4F,.29F};spec.interaction=p;}
    else spec.disable_interactions=true;
    return spec;
}
void key_direct(RuntimeModule& runtime,MockHost& h,sdk::Key key,bool down){sdk::Event e{};e.kind=sdk::EventKind::key;e.code=static_cast<std::uint32_t>(key);e.flags=down?1:0;runtime.event(&h.api,e);}
void test_real_scene_no_synthetic_fallback_and_disabled_interactions(){
    MockHost h;h.has_rig=true;auto spec=palmetto_scene_spec();RuntimeModule wrong_neutral(spec);CHECK(!wrong_neutral.start(&h.api));
    spec.neutral_fixture=false;RuntimeModule no_profile(spec);CHECK(!no_profile.start(&h.api));
    spec=real_spec(false);auto missing=spec;missing.disable_interactions=false;RuntimeModule no_choice(missing);CHECK(!no_choice.start(&h.api));
    auto t=*spec.inspected_timing;--t.tap.windup_ticks;auto bad=spec;bad.inspected_timing=t;RuntimeModule wrong_duration(bad);CHECK(!wrong_duration.start(&h.api));
    RuntimeModule intermediate(spec);CHECK(intermediate.start(&h.api));
    key_direct(intermediate,h,sdk::Key::f,true);key_direct(intermediate,h,sdk::Key::b,true);key_direct(intermediate,h,sdk::Key::space,true);
    for(unsigned n=0;n<100;++n){intermediate.update(&h.api,fixed_tick);}
    key_direct(intermediate,h,sdk::Key::space,false);intermediate.update(&h.api,fixed_tick);CHECK(h.npc_nonzero[0]==0&&h.npc_nonzero[1]==0);
    intermediate.stop(&h.api);
}
void test_verified_real_interaction_profile_and_drift(){
    MockHost h;h.has_rig=true;auto spec=real_spec(true);auto uncalibrated=spec;uncalibrated.interaction->window.reviewed_native_dummy_calibration=false;RuntimeModule no_native_receipt(uncalibrated);CHECK(!no_native_receipt.start(&h.api));auto bad=spec;bad.interaction->actor.height=1.8F;RuntimeModule wrong(bad);CHECK(!wrong.start(&h.api));
    RuntimeModule allowed(spec);CHECK(allowed.start(&h.api));key_direct(allowed,h,sdk::Key::f,true);key_direct(allowed,h,sdk::Key::space,true);allowed.update(&h.api,fixed_tick);
    h.actor_height=1.8F;allowed.update(&h.api,fixed_tick);key_direct(allowed,h,sdk::Key::space,false);h.actor_height=1.5F;
    for(unsigned n=0;n<150;++n){allowed.update(&h.api,fixed_tick);}CHECK(h.npc_nonzero[0]==0&&h.npc_nonzero[1]==0);
    allowed.stop(&h.api);
}
void test_current_authored_facing_and_dummy_spacing(){
    MockHost h;auto a=h.objects[2],d=h.objects[5];
    const InteractionWindow w{true,.8F,.22F,.25F};
    d.position[2]=1.0;CHECK(actual_game_dummy_window(a,d,w,1.25F,.15F,0,true,true));
    auto reject=[&](sdk::EntitySnapshot target){CHECK(!actual_game_dummy_window(a,target,w,1.25F,.15F,0,true,true));};
    d.position[2]=.7;reject(d);d.position[2]=1.5;reject(d);d.position[2]=-1.0;reject(d);
    d.position[2]=1.0;d.position[0]=.3;reject(d);d.position[2]=.81;d.position[0]=.21;reject(d); // generic synthetic heading bound
    d.position[0]=0;d.position[2]=1.0;d.position[1]=.2;reject(d);d.position[1]=0;d.region=2;reject(d);d.region=1;
    CHECK(!actual_game_dummy_window(a,d,w,1.25F,.15F,0,false,true));
    CHECK(!actual_game_dummy_window(a,d,w,1.25F,.15F,0,true,false));
    a.rotation[1]=.70710678F;a.rotation[3]=.70710678F;reject(d); // camera request cannot rotate readback
    d.position[2]=0;d.position[0]=1.0;CHECK(actual_game_dummy_window(a,d,w,1.25F,.15F,0,true,true));
    a.scale[0]=2;reject(d);a.scale[0]=1;a.rotation[0]=.1F;reject(d);
}
void test_real_synthetic_dummy_one_shot_and_negative_geometry(){
    const auto exercise=[](double x,double z,double y,bool ray,bool positive,bool grounded=true,bool attached=false){
#if defined(PALMETTO_SYNTHETIC_SMOKE_OBSERVER)
        interaction_test_accepted_events=0;
#endif
        MockHost h;h.has_rig=true;h.objects[5].position[0]=x;h.objects[5].position[1]=y;h.objects[5].position[2]=z;
        h.ray_ok=ray;h.npc_grounded=grounded;h.npc_attached=attached;auto spec=real_spec(true);RuntimeModule m(spec);CHECK(m.start(&h.api));
        key_direct(m,h,sdk::Key::f,true);m.update(&h.api,fixed_tick);
        key_direct(m,h,sdk::Key::space,true);m.update(&h.api,fixed_tick);
        key_direct(m,h,sdk::Key::space,false);m.update(&h.api,fixed_tick);
        for(unsigned i=0;i<250;++i)m.update(&h.api,fixed_tick);
        CHECK((h.npc_nonzero[0]>0)==positive&&h.npc_nonzero[1]==0);
        const auto previous=h.npc_nonzero[0];for(unsigned i=0;i<140;++i)m.update(&h.api,fixed_tick);
        CHECK(h.npc_nonzero[0]==previous); // reaction expired; no repeated strike for an input edge
#if defined(PALMETTO_SYNTHETIC_SMOKE_OBSERVER)
        CHECK(interaction_test_accepted_events==(positive?1U:0U));
#endif
        m.stop(&h.api);
    };
    exercise(0,1.0,0,true,true);exercise(0,.7,0,true,false);
    exercise(0,1.5,0,true,false);exercise(.3,1.0,0,true,false);
    exercise(0,-1.0,0,true,false);exercise(0,1.0,.2,true,false);
    exercise(0,1.0,0,false,false);exercise(0,1.0,0,true,false,false);exercise(0,1.0,0,true,false,true,true);
}
void test_lost_geometry_clears_owned_dummy_motion(){
    for(bool region_drift:{false,true}){
        MockHost h;h.has_rig=true;h.objects[5].position[2]=1.0;
        RuntimeModule m(real_spec(true));CHECK(m.start(&h.api));
        key_direct(m,h,sdk::Key::f,true);m.update(&h.api,fixed_tick);
        key_direct(m,h,sdk::Key::space,true);m.update(&h.api,fixed_tick);
        key_direct(m,h,sdk::Key::space,false);m.update(&h.api,fixed_tick);
        for(unsigned i=0;i<200&&!h.npc_nonzero[0];++i)m.update(&h.api,fixed_tick);
        CHECK(h.npc_last_motion[0]>0);
        if(region_drift)h.objects[5].region=2;else h.actor_height=1.8F;
        m.update(&h.api,fixed_tick);CHECK(h.npc_last_motion[0]==0&&h.npc_zero[0]>0);
        const auto zero_count=h.npc_zero[0];h.npc_attached=true;
        m.update(&h.api,fixed_tick);CHECK(h.npc_zero[0]==zero_count);
        m.stop(&h.api);
    }
    // A movement-only stage never owns any dummy motion.
    MockHost h;h.has_rig=true;RuntimeModule intermediate(real_spec(false));CHECK(intermediate.start(&h.api));
    for(unsigned n=0;n<10;++n)intermediate.update(&h.api,fixed_tick);
    CHECK(h.npc_zero[0]==0&&h.npc_nonzero[0]==0);
    intermediate.stop(&h.api);
}
void test_read_only_stop_and_payload_sizes(){
    Module m;m.start();sdk::Event invalid{};invalid.size=1;invalid.kind=sdk::EventKind::key;invalid.code=static_cast<std::uint32_t>(sdk::Key::space);invalid.flags=1;
    m.module.event(m.module.state,&m.h.api,&invalid);m.tick();CHECK(m.h.positive_jumps==0);
    sdk::Frame f{};f.size=1;f.clear_color={1,1,1,1};m.module.frame(m.module.state,&m.h.api,&f);CHECK(f.clear_color.red==1);
    const auto players=m.h.player_commands,drives=m.h.drive_commands;m.module.stop(m.module.state,&m.h.api);m.live=false;
    CHECK(m.h.player_commands==players&&m.h.drive_commands==drives);
}
void test_trace_native_field_mapping(){
    struct Native {bool connected=true,south=true,cancel=true,north=true,view=true,hold=true,off=true;float lt=.6F,rt=.7F,move_x=.1F,move_y=.2F,x=.3F,y=.4F;};
    const auto p=map_existing_native_pad(Native{});CHECK(p.connected&&p.a&&p.b&&p.y&&p.view&&p.radio_hold&&p.radio_off&&p.lt==.6F&&std::abs(p.look.z-(.4F/.5F)*((.5F-.16F)/.84F))<1e-5F);
}
#if defined(PALMETTO_TEST_SHARED_GAMEPAD)
extern "C" void vice_enable_gamepad_v1() noexcept;
void shared_tick(Module& m,std::uint32_t buttons){m.h.shared_pad.next(buttons);++m.h.ticks;m.tick();}
void arm_shared(Module& m) {test_native_pad::subscribe(m.h);m.start();shared_tick(m,0);shared_tick(m,0);}
void test_shared_native_module_move_camera_tap(){
    vice_enable_gamepad_v1(); // exact marker linked from actual game module
    Module m;arm_shared(m);const auto initial=m.h.last_camera;
    m.h.shared_pad.sample.left_y=.8F;m.h.shared_pad.sample.right_x=.75F;
    shared_tick(m,0);CHECK(m.h.shared_pad.reads==3&&m.h.last_player.z>0&&m.h.last_camera.rotation[1]!=initial.rotation[1]);
    m.h.shared_pad.sample.left_y=m.h.shared_pad.sample.right_x=0;
    shared_tick(m,0);
    shared_tick(m,pad_edge(PadEdge::view));CHECK(m.h.first_person_calls==1);
    shared_tick(m,0);const auto count=m.h.first_person_calls;
    m.h.shared_pad.tap(PadEdge::view);m.tick();CHECK(m.h.first_person_calls==count); // coalesced toggle to third person
    m.h.shared_pad.tap(PadEdge::x);m.tick();CHECK(m.h.positive_jumps==1); // rig40: controller X hops
    shared_tick(m,0);CHECK(m.h.positive_jumps==1);
    const auto reads=m.h.shared_pad.reads;sdk::Frame frame{};m.module.frame(m.module.state,&m.h.api,&frame);
    CHECK(m.h.shared_pad.reads==reads);
}
void test_shared_native_focus_and_real_short_tap(){
    for(bool kick:{false,true}){
        Module m;arm_shared(m);
        m.h.shared_pad.sample.left_trigger=.7F;shared_tick(m,0);
        CHECK(m.h.hint.find("focus has no")==std::string::npos);
        if(kick){m.h.shared_pad.tap(PadEdge::a);m.tick();}
        else {m.h.shared_pad.tap(PadEdge::b);m.tick();}
        for(unsigned n=0;n<90;++n)shared_tick(m,0);
        CHECK(m.h.npc_nonzero[0]>0&&m.h.npc_nonzero[1]==0&&m.h.positive_jumps==0);
    }
    Module m;arm_shared(m);
    m.h.shared_pad.sample.left_trigger=.7F;shared_tick(m,pad_edge(PadEdge::a));
    CHECK(m.h.hint.find("charge held")!=std::string::npos);
    for(unsigned n=0;n<110;++n)shared_tick(m,pad_edge(PadEdge::a));
    shared_tick(m,0);
    for(unsigned n=0;n<90;++n)shared_tick(m,0);
    CHECK(m.h.npc_nonzero[0]>0&&m.h.npc_nonzero[1]==0&&m.h.positive_jumps==0);
}
void test_shared_native_vehicle_and_reverse(){
    Module m;arm_shared(m);
    shared_tick(m,pad_edge(PadEdge::y));CHECK(m.h.attach_calls==1&&m.h.attachment.attached);
    m.h.shared_pad.sample.right_trigger=.8F;m.h.shared_pad.sample.left_x=.6F;
    shared_tick(m,0);CHECK(std::abs(m.h.last_throttle-0.7905759F)<1e-5F&&m.h.last_steering>0); // rig40 shape_trigger
    m.h.shared_pad.sample.right_trigger=0;m.h.shared_pad.sample.left_trigger=.7F;
    m.h.vehicle.forward_speed=2;shared_tick(m,0);CHECK(m.h.last_throttle==0&&std::abs(m.h.last_brake-0.6858639F)<1e-5F);
    m.h.vehicle.forward_speed=.1F;shared_tick(m,0);CHECK(std::abs(m.h.last_throttle+0.6858639F)<1e-5F&&m.h.last_brake==0);
    m.h.vehicle.forward_speed=-1;shared_tick(m,0);CHECK(std::abs(m.h.last_throttle+0.6858639F)<1e-5F&&m.h.last_brake==0);
    m.h.detach_ok=true;shared_tick(m,pad_edge(PadEdge::radio));
    shared_tick(m,pad_edge(PadEdge::radio)|pad_edge(PadEdge::y));CHECK(m.h.detach_calls==0);
    shared_tick(m,0);shared_tick(m,pad_edge(PadEdge::y));CHECK(m.h.detach_calls==1&&!m.h.attachment.attached);
}
void test_shared_native_gap_requires_raw_neutral(){
    Module m;arm_shared(m);
    m.h.shared_pad.sample.left_y=.7F;shared_tick(m,0);CHECK(m.h.last_player.z>0);
    ++m.h.shared_pad.sample.sequence; // one skipped accepted snapshot
    m.h.shared_pad.sample.left_y=.2F;shared_tick(m,0);CHECK(m.h.last_player.z==0);
    // .2 would be below the previous rescaled neutral threshold, not the
    // actual physical neutral deadzone. Held motion cannot rearm.
    shared_tick(m,0);shared_tick(m,0);CHECK(m.h.last_player.z==0);
    m.h.shared_pad.sample.left_y=0;shared_tick(m,0);shared_tick(m,0);
    m.h.shared_pad.sample.left_y=.7F;shared_tick(m,0);CHECK(m.h.last_player.z>0);
}
void test_shared_native_loss_legacy_and_explicit_provider(){
    Module m;arm_shared(m);
    m.h.shared_pad.sample.left_trigger=.8F;shared_tick(m,pad_edge(PadEdge::a));
    CHECK(m.h.hint.find("charge held")!=std::string::npos);
    m.h.shared_pad.sample.connected=0;shared_tick(m,0);
    m.h.shared_pad.sample.connected=1;shared_tick(m,pad_edge(PadEdge::a));
    m.h.shared_pad.sample.left_trigger=0;shared_tick(m,0);shared_tick(m,0);
    for(unsigned n=0;n<100;++n)shared_tick(m,0);
    CHECK(m.h.npc_nonzero[0]==0&&m.h.positive_jumps==0);
    m.h.shared_pad.sample.connected=0;shared_tick(m,0);
    m.key(sdk::Key::x,true);shared_tick(m,0);CHECK(m.h.positive_jumps==1); // rig40: X hops, Space sprints
    Module legacy;test_native_pad::subscribe(legacy.h);
    legacy.h.api.size=sdk::host_api_v1_local_first_person_extent;legacy.start();
    legacy.key(sdk::Key::x,true);legacy.tick();CHECK(legacy.h.positive_jumps==1&&legacy.h.shared_pad.reads==0);
    MockHost explicit_host;test_native_pad::subscribe(explicit_host);
    RuntimeModule explicit_module(palmetto_scene_spec(),&synthetic_provider);CHECK(explicit_module.start(&explicit_host.api));
    sample={};sample.connected=true;explicit_module.update(&explicit_host.api,fixed_tick);
    sample.use_x_available=true;sample.use_x_held=true;explicit_module.update(&explicit_host.api,fixed_tick);CHECK(explicit_host.positive_jumps==1&&explicit_host.shared_pad.reads==0);
    explicit_module.stop(&explicit_host.api);
}
#endif
#if defined(VICE_GAME_SDK_VEHICLE_LAMP_DRIVER_V1)
template<class H> void wire_lamps(H& h){
 h.api.read_component_schema=[](void*,sdk::EntityId id,sdk::ComponentSchema* out) noexcept {
   if(!vice_bridge::equal(id,*parse_uuid("1db2ef12-eebf-42c9-b6b5-235e671b6cfb")))return sdk::Result::not_found;
   *out={};out->type=id;out->field_count=3;std::strcpy(out->name,"Vehicle lamp state");
   const char* names[]={"headlamps","reverse_gear","service_brake"};
   for(unsigned i=0;i<3;i++){out->fields[i].id=i+1;out->fields[i].kind=sdk::ComponentKind::boolean;std::strcpy(out->fields[i].name,names[i]);}
   return sdk::Result::success;};
 h.api.read_component=[](void* p,sdk::EntityId owner,sdk::EntityId type,sdk::ComponentData* out) noexcept {
   auto& h=*static_cast<H*>(p);
   if(!vice_bridge::equal(type,*parse_uuid("1db2ef12-eebf-42c9-b6b5-235e671b6cfb"))||!vice_bridge::equal(owner,h.roles.vehicle)||!h.has_lamps)return sdk::Result::no_component;
   *out={};out->type=type;out->field_count=3;
   for(unsigned i=0;i<3;i++){out->fields[i].id=i+1;out->fields[i].kind=sdk::ComponentKind::boolean;out->fields[i].boolean=h.lamp_bits[i];}
   return sdk::Result::success;};
 h.api.set_component=[](void* p,sdk::EntityId owner,const sdk::ComponentData* row) noexcept {
   auto& h=*static_cast<H*>(p);if(!vice_bridge::equal(owner,h.roles.vehicle)||!h.has_lamps||row->field_count!=3)return sdk::Result::invalid_argument;
   for(unsigned i=0;i<3;i++)h.lamp_bits[i]=row->fields[i].boolean;
   ++h.lamp_writes;return sdk::Result::success;};
}
void test_keyboard_driver_lamps(){
 Module m;wire_lamps(m.h);m.start();m.key(sdk::Key::l,true);m.tick();m.key(sdk::Key::l,false);
 CHECK(!m.h.lamp_bits[0]&&!m.h.lamp_writes);
 m.key(sdk::Key::e,true);m.tick();m.key(sdk::Key::e,false);m.tick();CHECK(m.h.attachment.attached);
 m.key(sdk::Key::l,true);m.tick();CHECK(m.h.lamp_bits[0]&&m.h.lamp_writes==1);
 m.key(sdk::Key::l,true,true);m.tick();CHECK(m.h.lamp_writes==1);
 m.key(sdk::Key::s,true);m.tick();CHECK(m.h.lamp_bits[1]);m.key(sdk::Key::s,false);m.tick();CHECK(m.h.lamp_bits[1]);
 m.key(sdk::Key::space,true);m.tick();CHECK(m.h.lamp_bits[2]);m.focus(false);m.tick();
 CHECK(m.h.lamp_bits[0]&&!m.h.lamp_bits[1]&&!m.h.lamp_bits[2]);
 Module n;wire_lamps(n.h);n.h.has_lamps=false;n.start();n.key(sdk::Key::e,true);n.tick();n.key(sdk::Key::l,true);n.tick();CHECK(n.h.lamp_writes==0);
}
#if defined(PALMETTO_TEST_SHARED_GAMEPAD)
void test_shared_driver_lamps(){
 Module m;wire_lamps(m.h);arm_shared(m);shared_tick(m,pad_edge(PadEdge::y));shared_tick(m,0);
 shared_tick(m,pad_edge(PadEdge::lights));CHECK(m.h.lamp_bits[0]);shared_tick(m,0);
 m.h.shared_pad.sample.left_trigger=.7f;m.h.vehicle.forward_speed=3;shared_tick(m,0);CHECK(m.h.lamp_bits[2]&&!m.h.lamp_bits[1]);
 m.h.vehicle.forward_speed=0;shared_tick(m,0);CHECK(m.h.lamp_bits[1]&&!m.h.lamp_bits[2]);
 m.h.shared_pad.sample.left_trigger=0;shared_tick(m,0);CHECK(m.h.lamp_bits[1]);
 auto before=m.h.lamp_writes;m.h.vehicle.forward_speed=std::numeric_limits<float>::quiet_NaN();
 shared_tick(m,pad_edge(PadEdge::lights));CHECK(m.h.lamp_writes==before&&m.h.lamp_bits[0]&&m.h.lamp_bits[1]&&!m.h.lamp_bits[2]);
 m.h.vehicle.forward_speed=0;shared_tick(m,0);CHECK(m.h.lamp_writes==before&&m.h.lamp_bits[1]);
 shared_tick(m,pad_edge(PadEdge::radio)|pad_edge(PadEdge::lights));CHECK(m.h.lamp_bits[0]);
 shared_tick(m,0);m.h.drive_ok=false;shared_tick(m,pad_edge(PadEdge::lights));CHECK(m.h.lamp_bits[0]);
 m.h.drive_ok=true;shared_tick(m,0);CHECK(m.h.lamp_bits[0]);
}
#endif
#endif
int main(){const std::array tests={
#if defined(VICE_GAME_SDK_VEHICLE_LAMP_DRIVER_V1)
    test_keyboard_driver_lamps,
#if defined(PALMETTO_TEST_SHARED_GAMEPAD)
    test_shared_driver_lamps,
#endif
#endif
    test_role_parser_and_start_gate,test_keyboard_hop_and_wrong_tick,test_actual_keyboard_charge_and_one_neighbor,
    test_focus_loss_cancels_charge,test_vehicle_authority_and_neutral,test_postmutation_unrelated_carrier_not_camera_or_radio,test_camera_toggle_and_actual_world_tick,test_external_provider_capability_and_disconnect,test_trace_native_field_mapping,test_real_scene_no_synthetic_fallback_and_disabled_interactions,test_verified_real_interaction_profile_and_drift,test_current_authored_facing_and_dummy_spacing,test_real_synthetic_dummy_one_shot_and_negative_geometry,test_lost_geometry_clears_owned_dummy_motion,test_read_only_stop_and_payload_sizes
#if defined(PALMETTO_TEST_SHARED_GAMEPAD)
    ,test_shared_native_module_move_camera_tap,test_shared_native_focus_and_real_short_tap,test_shared_native_vehicle_and_reverse,test_shared_native_gap_requires_raw_neutral,test_shared_native_loss_legacy_and_explicit_provider
#endif
    };
    unsigned count=0;for(auto t:tests){try{t();++count;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
    std::cout<<count<<" exported VICE module entry synthetic host cases passed (no VICE engine or game scene loaded)\n";}
