#include <palmetto/runtime_module.hpp>
#include "fixtures/radio/scene_bindings.hpp"
#include "fixtures/radio/palmetto_local_pad_provider.hpp"
#include <cstring>
#include <iostream>
#include <stdexcept>
#if defined(PALMETTO_TEST_SHARED_GAMEPAD)
#include "native_gamepad_feed.hpp"
#endif
using namespace palmetto;
using namespace synthetic_radio;
extern "C" bool vice_game_module_load(std::uint32_t,const sdk::HostApi*,sdk::ModuleApi*) noexcept;
#define CHECK(x) do{if(!(x))throw std::runtime_error(std::string(__func__)+":"+std::to_string(__LINE__)+" " #x);}while(false)
namespace {
struct Host {
    sdk::HostApi api{}; SceneRoles roles=*resolve_roles(palmetto_scene_spec());
#if defined(PALMETTO_TEST_SHARED_GAMEPAD)
    test_native_pad::Feed shared_pad{};
#endif
    std::array<sdk::EntitySnapshot,7> objects{};sdk::CharacterAttachmentSnapshot attachment{};
    struct Output {bool bound=false,relative=false,playing=false;float gain=0;std::uint64_t phase=0;};
    std::array<Output,2> radio{};std::uint64_t clock=0;
    unsigned binds=0,relative_calls=0,controls=0,drives=0,attaches=0,detaches=0,malformed=0;
    bool preplaying=false,device_active=false,probe_invalid=false,probe_bound=false;
    static unsigned index(sdk::EntityId id) noexcept {for(unsigned i=0;i<2;++i)if(vice_bridge::equal(id,*parse_uuid(outputs[i])))return i;return 2;}
    Host(){
        api.context=this;
#if defined(PALMETTO_TEST_SHARED_GAMEPAD)
        shared_pad.sample.connected=0;test_native_pad::subscribe(*this);
#endif
        const auto set=[&](unsigned n,sdk::EntityId id,unsigned flags,double x,double z){auto& e=objects[n];e.id=id;e.flags=flags;e.region=1;e.fidelity=2;e.position[0]=x;e.position[2]=z;};
        set(0,roles.environment,3,0,0);set(1,roles.spawn,1,0,0);set(2,roles.actor,5,0,0);set(3,roles.camera,1,0,-4);
        set(4,roles.vehicle,3,-2,0);set(5,roles.npcs[0],5,0,1.5);set(6,roles.npcs[1],5,2,3.4);
        api.read_entity=[](void* p,sdk::EntityId id,sdk::EntitySnapshot* out) noexcept {auto& h=*static_cast<Host*>(p);for(const auto& e:h.objects)if(vice_bridge::equal(id,e.id)){*out=e;return sdk::Result::success;}return sdk::Result::not_found;};
        api.read_character=[](void* p,sdk::EntityId id,sdk::CharacterSnapshot* out) noexcept {auto& h=*static_cast<Host*>(p);if(!vice_bridge::equal(id,h.roles.actor)&&!vice_bridge::equal(id,h.roles.npcs[0])&&!vice_bridge::equal(id,h.roles.npcs[1]))return sdk::Result::no_character;*out={};out->height=1.4F;out->radius=.3F;out->ground_state=vice_bridge::equal(id,h.roles.actor)&&h.attachment.attached?sdk::CharacterGroundState::unsupported:sdk::CharacterGroundState::grounded;return sdk::Result::success;};
        api.read_character_attachment=[](void* p,sdk::EntityId id,sdk::CharacterAttachmentSnapshot* out) noexcept {auto& h=*static_cast<Host*>(p);if(vice_bridge::equal(id,h.roles.actor)){*out=h.attachment;return sdk::Result::success;}if(vice_bridge::equal(id,h.roles.npcs[0])||vice_bridge::equal(id,h.roles.npcs[1])){*out={};return sdk::Result::success;}return sdk::Result::no_character;};
        api.control_character=[](void*,sdk::EntityId,sdk::Vector3,float) noexcept {return sdk::Result::success;};
        api.read_vehicle=[](void* p,sdk::EntityId id,sdk::VehicleSnapshot* out) noexcept {auto& h=*static_cast<Host*>(p);if(!vice_bridge::equal(id,h.roles.vehicle))return sdk::Result::no_vehicle;*out=sdk::VehicleSnapshot{};return sdk::Result::success;};
        api.control_vehicle=[](void* p,sdk::EntityId id,float t,float,float) noexcept {auto& h=*static_cast<Host*>(p);if(!vice_bridge::equal(id,h.roles.vehicle))return sdk::Result::no_vehicle;if(t>0)++h.drives;return sdk::Result::success;};
        api.attach_character=[](void* p,sdk::EntityId a,sdk::EntityId c,sdk::Vector3,float) noexcept {auto& h=*static_cast<Host*>(p);if(!vice_bridge::equal(a,h.roles.actor)||!vice_bridge::equal(c,h.roles.vehicle))return sdk::Result::invalid_argument;h.attachment.attached=1;h.attachment.carrier=c;++h.attaches;return sdk::Result::success;};
        api.detach_character=[](void* p,sdk::EntityId a,sdk::Vector3,float,float) noexcept {auto& h=*static_cast<Host*>(p);if(!vice_bridge::equal(a,h.roles.actor))return sdk::Result::invalid_argument;h.attachment={};++h.detaches;return sdk::Result::success;};
        api.read_animation=[](void* p,sdk::EntityId id,sdk::AnimationSnapshot* out) noexcept {auto& h=*static_cast<Host*>(p);if(!vice_bridge::equal(id,h.roles.actor))return sdk::Result::no_animation;*out={};out->clip=3;out->duration=3;out->node_count=42;out->part_count=1;std::memcpy(out->clip_name,"Idle",5);return sdk::Result::success;};
        api.read_camera_pose=[](void*,sdk::EntityId,sdk::CameraPose* out) noexcept {*out={};return sdk::Result::success;};
        api.set_camera_pose=[](void*,sdk::EntityId,const sdk::CameraPose*) noexcept {return sdk::Result::success;};
        api.raycast_solid=[](void*,const sdk::SolidRayQuery*,sdk::SolidRaySnapshot* out) noexcept {*out={};return sdk::Result::success;};
        api.read_audio=[](void* p,sdk::EntityId id,sdk::AudioSnapshot* out) noexcept {
            auto& h=*static_cast<Host*>(p);const auto n=index(id);*out={};out->pitch=1;
            if(vice_bridge::equal(id,*parse_uuid(probe))){out->output_active=h.device_active?1U:0U;out->duration=1;out->playing=h.probe_invalid?1U:0U;return sdk::Result::success;}
            if(n<2){const auto& o=h.radio[n];out->gain=o.gain;out->playing=o.playing||(h.preplaying&&n==0);return sdk::Result::success;}
            for(const auto& cue:cues)if(vice_bridge::equal(id,*parse_uuid(cue.entity)))return sdk::Result::success;
            return sdk::Result::not_found;
        };
        api.bind_audio_program=[](void* p,sdk::EntityId id,const sdk::EntityId* list,std::uint32_t count,std::uint64_t phase) noexcept {
            auto& h=*static_cast<Host*>(p);const auto n=index(id);
            if(n>=2||count!=2||h.radio[n].bound||!list||phase!=catalogue[n].initial_phase)return sdk::Result::invalid_argument;
            for(unsigned j=0;j<2;++j)if(!vice_bridge::equal(list[j],*parse_uuid(catalogue[n].cues[j].entity)))return sdk::Result::invalid_argument;
            h.radio[n]={true,false,true,0,phase};++h.binds;return sdk::Result::success;
        };
        api.set_audio_program_listener_relative=[](void* p,sdk::EntityId id,std::uint32_t on) noexcept {auto& h=*static_cast<Host*>(p);const auto n=index(id);if(n>=2||!h.radio[n].bound||on!=1)return sdk::Result::invalid_argument;h.radio[n].relative=true;++h.relative_calls;return sdk::Result::success;};
        api.read_audio_program=[](void* p,sdk::EntityId id,sdk::AudioProgramSnapshot* out) noexcept {
            auto& h=*static_cast<Host*>(p);const auto n=index(id);
            if(vice_bridge::equal(id,*parse_uuid(probe)))return h.probe_bound?sdk::Result::success:sdk::Result::not_found;
            if(n>=2||!h.radio[n].bound)return sdk::Result::not_found;
            if(h.malformed==n+1){*out={};out->cue_count=99;return sdk::Result::success;}
            *out={};out->cue_count=2;out->cycle_frames=100;out->program_frame=(h.radio[n].phase+h.clock)%100;
            out->cue_index=out->program_frame>=50?1:0;out->cue_frame=out->program_frame%50;return sdk::Result::success;
        };
        api.control_audio=[](void* p,sdk::EntityId id,float gain,float pitch,std::uint32_t playing,std::uint32_t restart) noexcept {
            auto& h=*static_cast<Host*>(p);const auto n=index(id);if(n>=2||!h.radio[n].bound||pitch!=1||playing!=1||restart)return sdk::Result::invalid_argument;
            h.radio[n].gain=gain;++h.controls;return sdk::Result::success;
        };
    }
};
struct Module {
    Host h;sdk::ModuleApi api{};bool live=false;
    Module(){CHECK(vice_game_module_load(sdk::abi_version,&h.api,&api));}
    ~Module(){stop();if(api.state)api.destroy(api.state);}
    bool start(){live=api.start(api.state,&h.api);return live;}
    void stop(){if(live){api.stop(api.state,&h.api);live=false;}}
    void tick(unsigned frames=10){
        h.clock+=frames;local.clock+=frames;
#if defined(PALMETTO_TEST_SHARED_GAMEPAD)
        auto& f=h.shared_pad;f.sample.connected=pad.connected?1U:0U;
        f.sample.right_x=pad.look.x;f.sample.right_y=pad.look.z;
        auto bits=(pad.radio_hold?pad_edge(PadEdge::radio):0U)|(pad.radio_off?pad_edge(PadEdge::x):0U);
        f.next(bits);
#endif
        api.update(api.state,&h.api,fixed_tick);
    }
    void key(sdk::Key key,bool held){sdk::Event e{};e.kind=sdk::EventKind::key;e.flags=held?1U:0U;e.code=static_cast<std::uint32_t>(key);api.event(api.state,&h.api,&e);}
    void tap(sdk::Key k){key(k,true);tick();key(k,false);tick();}
    void focus(bool active){sdk::Event e{};e.kind=sdk::EventKind::window_focus_changed;e.flags=active?1U:0U;api.event(api.state,&h.api,&e);}
    void enter(){tap(sdk::Key::e);CHECK(h.attachment.attached&&seen.state.cabin_active);}
    void exit(){tap(sdk::Key::e);CHECK(!h.attachment.attached&&!seen.state.cabin_active);}
};
void reset(){seen={};pad={};duplicate=false;with_radio=true;local_source=false;mixed_source=false;local={};}
void layout_exact_and_direct_mounted_off(){
    reset();radio_display::WheelLayout layout{};
    CHECK(layout.configure(2,{})&&layout.count==2&&layout.slots[0]==0&&layout.slots[1]==1);
    const std::array<radio_display::Selection,3> missing={0,std::nullopt,std::nullopt},out_of_range={0,1,2};
    CHECK(!layout.configure(2,missing)&&!layout.configure(2,out_of_range)&&!layout.configure(2,duplicate_slots));
    CHECK(layout.configure(2,slots)&&layout.clockface&&layout.slot_of(1)==2&&!layout.aimed_slot(0,0)&&!layout.aimed_slot(NAN,.8F));
    CHECK(layout.aimed_slot(0,1)==0&&layout.aimed_slot(1,0)==2&&layout.aimed_slot(0,-1)==4&&layout.aimed_slot(-1,0)==6);
    CHECK(layout.aimed_slot(.92388F,-.382683F,2)==2&&layout.aimed_slot(.707107F,-.707107F,2)==3);
    Host h;RadioPort port;const auto spec=palmetto_scene_spec();
    CHECK(port.start(&h.api,spec,*resolve_roles(spec)));KeyboardIntent keyboard{};keyboard.radio_next=true;
    port.update(&h.api,true,{},keyboard);CHECK(h.radio[0].gain==1);
    PadIntent off{};off.radio_off=true;port.update(&h.api,true,off,{});
    CHECK(!seen.state.tuned&&h.radio[0].gain==0&&h.binds==2);
    port.close_writable(&h.api);CHECK(!seen.state.available);
}
void admission_and_no_public_media(){
    reset();Module m;CHECK(m.start());CHECK(m.h.binds==2&&m.h.relative_calls==2&&m.h.controls==0);
    m.tick();CHECK(seen.labels_ok&&seen.state.available&&!seen.state.cabin_active&&!seen.state.current);
    m.stop();CHECK(!seen.state.available&&m.h.controls==0);
    reset();duplicate=true;Module bad;CHECK(!bad.start()&&bad.h.binds==0);
    reset();Module owned;owned.h.preplaying=true;CHECK(!owned.start()&&owned.h.binds==0);
    reset();with_radio=false;Module absent;CHECK(absent.start());absent.tick();CHECK(!seen.count&&absent.h.binds==0);
}
void drive_tune_exit_reenter_continuous(){
    reset();Module m;CHECK(m.start());m.enter();m.tap(sdk::Key::r);
    CHECK(seen.state.tuned==0&&seen.metadata_ok&&m.h.radio[0].gain==1&&m.h.radio[1].gain==0);
    const auto prior=m.h.controls;const auto old_frame=seen.state.current->program.program_frame;
    m.key(sdk::Key::w,true);m.h.objects[4].position[0]+=100;m.h.objects[2].position[0]+=100;m.tick(27);
    CHECK(m.h.drives>0&&m.h.controls==prior&&m.h.radio[0].relative&&seen.state.current->program.program_frame==(old_frame+27)%100);
    m.key(sdk::Key::w,false);m.exit();CHECK(m.h.radio[0].gain==0&&seen.state.tuned==0);
    m.tick(73);m.enter();CHECK(m.h.radio[0].gain==1&&seen.state.current&&seen.state.current->program.program_frame==(10+m.h.clock)%100);
    CHECK(m.h.binds==2&&m.h.relative_calls==2);m.tap(sdk::Key::r);
    CHECK(seen.state.tuned==1&&seen.metadata_ok&&seen.state.current->program.program_frame==(60+m.h.clock)%100&&m.h.radio[0].gain==0&&m.h.radio[1].gain==1);
    m.tap(sdk::Key::x);CHECK(!seen.state.tuned&&!seen.state.current&&m.h.radio[1].gain==0&&m.h.binds==2);
}
void sparse_controller_hover_and_empty_cancel(){
    reset();Module m;CHECK(m.start());m.enter();m.tap(sdk::Key::r);CHECK(seen.state.tuned==0);
    pad.connected=true;m.tick();m.tick();const auto writes=m.h.controls;
    pad.radio_hold=true;pad.look={1,0};m.tick(); // authored slot2
    CHECK(seen.state.selector_open&&seen.state.hovered_slot==2&&seen.state.hovered==1&&seen.preview_ok&&seen.state.preview->requested_gain==0);
    CHECK(m.h.controls==writes&&m.h.radio[0].gain==1&&m.h.radio[1].gain==0);
    const auto old=seen.state.preview->program.program_frame;m.tick(49);
    CHECK(seen.preview_ok&&seen.state.preview->program.program_frame==(old+49)%100&&m.h.controls==writes);
    pad.look={.707107F,.707107F};m.tick(); // empty slot1
    CHECK(seen.state.hover==radio_display::Hover::empty&&seen.state.hovered_slot==1&&!seen.state.preview);
    pad.radio_hold=false;pad.look={};m.tick();CHECK(!seen.state.selector_open&&seen.state.tuned==0&&m.h.controls==writes);
    pad.radio_hold=true;pad.look={1,0};m.tick();pad.radio_hold=false;pad.look={};m.tick();
    CHECK(seen.state.tuned==1&&m.h.radio[0].gain==0&&m.h.radio[1].gain==1&&m.h.binds==2);
    pad.radio_hold=true;pad.radio_off=true;m.tick();CHECK(seen.state.hover==radio_display::Hover::off&&!seen.state.preview);
    pad.radio_hold=false;pad.radio_off=false;m.tick();CHECK(!seen.state.tuned&&m.h.radio[1].gain==0);
}
void malformed_metadata_and_focus_never_reuse_stale(){
    reset();Module m;CHECK(m.start());m.enter();m.tap(sdk::Key::r);
    m.h.malformed=1;m.tick();CHECK(seen.state.available&&!seen.state.current&&!seen.metadata_ok);
    m.h.malformed=0;m.tick();CHECK(seen.metadata_ok&&m.h.radio[0].gain==1);
    pad.connected=true;m.tick();m.tick();pad.radio_hold=true;pad.look={1,0};m.tick();CHECK(seen.preview_ok);
    m.h.malformed=2;m.tick();CHECK(!seen.state.preview&&m.h.radio[0].gain==1);
    m.h.malformed=0;m.focus(false);CHECK(!seen.state.selector_open&&!seen.state.cabin_active&&m.h.radio[0].gain==0);
    const auto writes=m.h.controls;m.stop();CHECK(!seen.state.available&&!seen.state.current&&m.h.controls==writes);
}
void local_headless_and_exact_all_station_admission(){
    reset();local_source=true;Module headless;CHECK(headless.start());headless.tick();
    headless.tap(sdk::Key::e);headless.tap(sdk::Key::r);headless.focus(false);headless.stop();
    CHECK(local.factories==0&&local.routes==0&&local.closes==0&&!seen.state.available&&headless.h.binds==0);
    reset();local_source=true;Module m;CHECK(m.start());m.h.device_active=true;m.tick();
    CHECK(local.factories==1&&local.prepares==1&&seen.state.available&&seen.state.slot_count==8&&seen.state.slots[6].station==3);
    m.enter();m.tap(sdk::Key::r);CHECK(local.selected==0&&local.audible&&seen.metadata_ok&&seen.state.current->sample_rate==44100);
    const auto switches=local.switches;
    pad.connected=true;m.tick();m.tick();pad.radio_hold=true;pad.look={1,0};m.tick();
    CHECK(seen.state.hovered==1&&seen.preview_ok&&seen.state.preview->requested_gain==0&&local.switches==switches&&local.selected==0);
    pad.radio_hold=false;pad.look={};m.tick();CHECK(local.selected==1&&local.audible&&local.switches==switches+1);
    pad.connected=false;m.tick();CHECK(!local.audible&&!seen.state.selector_open);
    m.tick();CHECK(local.audible); // same actual cabin retained after device fallback
    m.exit();CHECK(!local.audible&&local.selected==1&&seen.state.tuned==1);
    const auto before=seen.state.current->program.program_frame;m.tick(47);
    CHECK(seen.state.current->program.program_frame==(before+47)%100);
    m.enter();CHECK(local.audible&&local.selected==1&&local.factories==1&&m.h.controls==0);
    m.h.device_active=false;m.tick();CHECK(!local.audible&&!seen.state.available);
    m.h.device_active=true;m.tick();CHECK(local.audible&&local.factories==1);
    m.stop();CHECK(local.closes==1&&local.destructs==1&&!local.audible&&!seen.state.available&&m.h.controls==0);
}
void local_mixed_partial_probe_and_close_faults(){
    reset();local_source=true;mixed_source=true;Module mixed;CHECK(!mixed.start()&&local.factories==0&&mixed.h.binds==0);
    reset();local_source=true;Module busy;busy.h.probe_bound=true;CHECK(!busy.start()&&local.factories==0);
    reset();local_source=true;local.partial=true;Module partial;CHECK(partial.start());partial.h.device_active=true;partial.tick();
    CHECK(local.factories==1&&local.prepares==1&&local.closes==1&&!seen.state.available&&!local.audible);
    partial.tick();CHECK(local.factories==1&&partial.h.binds==0);partial.stop();
    reset();local_source=true;local.missing=4;Module incomplete;CHECK(incomplete.start());incomplete.h.device_active=true;incomplete.tick();
    CHECK(local.factories==1&&local.closes==1&&!seen.state.available&&!local.audible);incomplete.stop();
    reset();local_source=true;Module drift;CHECK(drift.start());drift.h.device_active=true;drift.tick();drift.enter();drift.tap(sdk::Key::r);
    CHECK(local.audible);drift.h.probe_invalid=true;drift.tick();CHECK(local.closes==1&&!seen.state.available&&!local.audible);
    drift.h.probe_invalid=false;drift.tick();CHECK(local.factories==1);drift.stop();
    reset();local_source=true;Module failed;CHECK(failed.start());failed.h.device_active=true;failed.tick();failed.enter();failed.tap(sdk::Key::r);
    local.close_failure=true;failed.stop();CHECK(seen.state.output_close_unconfirmed&&!seen.state.available&&local.factories==1);
}

}
int main(){try{
    layout_exact_and_direct_mounted_off();admission_and_no_public_media();drive_tune_exit_reenter_continuous();sparse_controller_hover_and_empty_cancel();malformed_metadata_and_focus_never_reuse_stale();local_headless_and_exact_all_station_admission();local_mixed_partial_probe_and_close_faults();
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}std::cout<<"7 radio integration source scenarios (6 real exported module) passed (synthetic clock and host, no audio)\n";}
