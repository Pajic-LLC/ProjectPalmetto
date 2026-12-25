#include <palmetto/runtime_module.hpp>
#include "../game/scene_bindings.hpp"
#include <iostream>
#include <stdexcept>
#include <string>
#include <array>
using namespace palmetto;
extern "C" bool vice_game_module_load(std::uint32_t,const sdk::HostApi*,sdk::ModuleApi*) noexcept;
#define CHECK(x) do {if(!(x))throw std::runtime_error(std::string(__func__)+":"+std::to_string(__LINE__)+" " #x);}while(false)
struct MockHost {
    sdk::HostApi api{};SceneRoles roles=*resolve_roles(palmetto_scene_spec());
    std::array<sdk::EntitySnapshot,7> objects{};sdk::CharacterAttachmentSnapshot attachment{};sdk::VehicleSnapshot vehicle{};
    bool attach_ok=true,detach_ok=false,ray_ok=true,entity_bad=false,has_rig=false;
    float actor_height=1.5F,actor_radius=.31F;
    unsigned player_commands=0,positive_jumps=0,drive_commands=0,brake_commands=0,attach_calls=0,detach_calls=0,camera_calls=0,first_person_calls=0;
    unsigned npc_nonzero[2]{};std::string hint;std::uint64_t ticks=29;float last_throttle=0;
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
            *out={};out->height=vice_bridge::equal(id,h.roles.actor)?h.actor_height:1.4F;out->radius=vice_bridge::equal(id,h.roles.actor)?h.actor_radius:.29F;out->ground_state=vice_bridge::equal(id,h.roles.actor)&&h.attachment.attached?sdk::CharacterGroundState::unsupported:sdk::CharacterGroundState::grounded;return sdk::Result::success;};
        api.read_character_attachment=[](void* p,sdk::EntityId id,sdk::CharacterAttachmentSnapshot* out) noexcept {
            auto& h=*static_cast<MockHost*>(p);if(vice_bridge::equal(id,h.roles.actor)){*out=h.attachment;return sdk::Result::success;}
            if(vice_bridge::equal(id,h.roles.npcs[0])||vice_bridge::equal(id,h.roles.npcs[1])){*out={};return sdk::Result::success;}return sdk::Result::no_character;};
        api.control_character=[](void* p,sdk::EntityId id,sdk::Vector3 v,float jump) noexcept {
            auto& h=*static_cast<MockHost*>(p);if(vice_bridge::equal(id,h.roles.actor)){++h.player_commands;if(jump>0)++h.positive_jumps;return h.attachment.attached?sdk::Result::attached:sdk::Result::success;}
            for(unsigned i=0;i<2;++i)if(vice_bridge::equal(id,h.roles.npcs[i])){if(std::hypot(v.x,v.z)>0)++h.npc_nonzero[i];return sdk::Result::success;}
            return sdk::Result::no_character;};
        api.read_vehicle=[](void* p,sdk::EntityId id,sdk::VehicleSnapshot* out) noexcept {
            auto& h=*static_cast<MockHost*>(p);if(!vice_bridge::equal(id,h.roles.vehicle))return sdk::Result::no_vehicle;*out=h.vehicle;return sdk::Result::success;};
        api.control_vehicle=[](void* p,sdk::EntityId id,float t,float,float b) noexcept {
            auto& h=*static_cast<MockHost*>(p);if(!vice_bridge::equal(id,h.roles.vehicle))return sdk::Result::no_vehicle;
            ++h.drive_commands;if(b==1)++h.brake_commands;h.last_throttle=t;return sdk::Result::success;};
        api.attach_character=[](void* p,sdk::EntityId actor,sdk::EntityId carrier,sdk::Vector3,float) noexcept {
            auto& h=*static_cast<MockHost*>(p);if(!vice_bridge::equal(actor,h.roles.actor)||!vice_bridge::equal(carrier,h.roles.vehicle))return sdk::Result::invalid_argument;
            ++h.attach_calls;if(!h.attach_ok)return sdk::Result::blocked;h.attachment.attached=1;h.attachment.carrier=carrier;return sdk::Result::success;};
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
            ++h.camera_calls;return sdk::Result::success;};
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
    Module m;m.start();m.key(sdk::Key::space,true);m.tick(0.03);CHECK(m.h.positive_jumps==0&&m.h.camera_calls==0);
    m.tick();CHECK(m.h.positive_jumps==0);m.key(sdk::Key::space,false);m.key(sdk::Key::space,true);m.tick();CHECK(m.h.positive_jumps==1);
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
    sample={};sample.connected=true;runtime.update(&h.api,fixed_tick);sample.a=true;runtime.update(&h.api,fixed_tick);CHECK(h.positive_jumps==1);
    sample.connected=false;runtime.update(&h.api,fixed_tick);CHECK(h.positive_jumps==1);sample.connected=true;runtime.update(&h.api,fixed_tick);CHECK(h.positive_jumps==1);
    runtime.stop(&h.api);
}
SceneSpec real_spec(bool enabled){
    static const std::array catalog={NamedClip{"Idle",3,3},NamedClip{"Hop",1,.6},NamedClip{"Hop_Fast",2,.467},NamedClip{"Lean_Back",9,3},NamedClip{"Tail_Kick",5,2.5},NamedClip{"Box",0,2.8},
      NamedClip{"Tail_Kick_Anticipate_Low",12,.25},NamedClip{"Tail_Kick_Anticipate_Full",13,.25},NamedClip{"Tail_Kick_Tap",15,1.0},NamedClip{"Tail_Kick_Release",16,1.12},NamedClip{"Box_Quick",17,.74}};
    auto spec=palmetto_scene_spec();spec.neutral_fixture=false;spec.reviewed_rig_geometry=true;spec.reviewed_static_charge_pair=true;spec.cooked_rig=catalog;
    StrikeParameters t;t.tap={50,69,120};t.kick={30,103,134};t.punch_windup=28;t.punch_recovery=60;t.punch_cooldown=89;spec.inspected_timing=t;
    if(enabled){InteractionProfile p{};p.reviewed_geometry=true;p.radius=1.9F;p.vertical=1;p.actor={1.5F,.31F};p.npcs[0]=p.npcs[1]={1.4F,.29F};spec.interaction=p;}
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
    MockHost h;h.has_rig=true;auto spec=real_spec(true);auto bad=spec;bad.interaction->actor.height=1.8F;RuntimeModule wrong(bad);CHECK(!wrong.start(&h.api));
    RuntimeModule allowed(spec);CHECK(allowed.start(&h.api));key_direct(allowed,h,sdk::Key::f,true);key_direct(allowed,h,sdk::Key::space,true);allowed.update(&h.api,fixed_tick);
    h.actor_height=1.8F;allowed.update(&h.api,fixed_tick);key_direct(allowed,h,sdk::Key::space,false);h.actor_height=1.5F;
    for(unsigned n=0;n<150;++n){allowed.update(&h.api,fixed_tick);}CHECK(h.npc_nonzero[0]==0&&h.npc_nonzero[1]==0);
    allowed.stop(&h.api);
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
    const auto p=map_existing_native_pad(Native{});CHECK(p.connected&&p.a&&p.b&&p.y&&p.view&&p.radio_hold&&p.radio_off&&p.lt==.6F&&p.look.z==.4F);
}
int main(){const std::array tests={test_role_parser_and_start_gate,test_keyboard_hop_and_wrong_tick,test_actual_keyboard_charge_and_one_neighbor,
    test_focus_loss_cancels_charge,test_vehicle_authority_and_neutral,test_camera_toggle_and_actual_world_tick,test_external_provider_capability_and_disconnect,test_trace_native_field_mapping,test_real_scene_no_synthetic_fallback_and_disabled_interactions,test_verified_real_interaction_profile_and_drift,test_read_only_stop_and_payload_sizes};
    unsigned count=0;for(auto t:tests){try{t();++count;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
    std::cout<<count<<" exported VICE module entry synthetic host cases passed (no VICE engine or game scene loaded)\n";}
