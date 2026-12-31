#include <palmetto/vice_bridge.hpp>
#include <iostream>
#include <stdexcept>
#include <string>
#include <array>
using namespace palmetto;
namespace bridge=palmetto::vice_bridge;
namespace sdk=vice::runtime::module;
#define CHECK(x) do { if(!(x))throw std::runtime_error(std::string(__func__)+":"+std::to_string(__LINE__)+" " #x); } while(false)
static sdk::EntityId entity(unsigned n){sdk::EntityId id{};id.bytes[15]=static_cast<std::uint8_t>(n);return id;}
struct FakeHost {
    sdk::HostApi api{};
    sdk::CharacterSnapshot character{};sdk::CharacterAttachmentSnapshot attachment{};sdk::AnimationSnapshot anim{};
    sdk::Result character_read=sdk::Result::success,attachment_read=sdk::Result::success,first_command=sdk::Result::success,
      attach_result=sdk::Result::blocked,detach_result=sdk::Result::blocked,neutral_result=sdk::Result::success;
    bool valid_vehicle=true,animation_available=true,radio_available=true,radio_malformed=false;
    std::uint32_t vehicle_size=sizeof(sdk::VehicleSnapshot);
    unsigned mix_calls=0;float mix_weight=0,mix_rate=1;
    unsigned char_calls=0,attach_calls=0,detach_calls=0,drive_calls=0,animation_calls=0,restarts=0,camera_calls=0,lens_calls=0,radio_calls=0;
    std::array<float,4> jumps{};sdk::Vector3 last_horizontal{};
    FakeHost(){
        api.context=this;character.ground_state=sdk::CharacterGroundState::grounded;
        api.read_character=[](void* p,sdk::EntityId id,sdk::CharacterSnapshot* out) noexcept {
            auto& f=*static_cast<FakeHost*>(p);if(!bridge::equal(id,entity(1)))return sdk::Result::not_found;*out=f.character;return f.character_read;};
        api.read_character_attachment=[](void* p,sdk::EntityId id,sdk::CharacterAttachmentSnapshot* out) noexcept {
            auto& f=*static_cast<FakeHost*>(p);if(!bridge::equal(id,entity(1)))return sdk::Result::not_found;*out=f.attachment;return f.attachment_read;};
        api.control_character=[](void* p,sdk::EntityId id,sdk::Vector3 h,float jump) noexcept {
            auto& f=*static_cast<FakeHost*>(p);if(!bridge::equal(id,entity(1)))return sdk::Result::not_found;
            if(f.char_calls<f.jumps.size())f.jumps[f.char_calls]=jump;
            f.last_horizontal=h;return f.char_calls++==0?f.first_command:sdk::Result::success;};
        api.read_vehicle=[](void* p,sdk::EntityId id,sdk::VehicleSnapshot* out) noexcept {
            auto& f=*static_cast<FakeHost*>(p);if(!f.valid_vehicle||!bridge::equal(id,entity(2)))return sdk::Result::no_vehicle;
            *out=sdk::VehicleSnapshot{};out->size=f.vehicle_size;return sdk::Result::success;};
        api.attach_character=[](void* p,sdk::EntityId id,sdk::EntityId vehicle,sdk::Vector3,float) noexcept {
            auto& f=*static_cast<FakeHost*>(p);if(!bridge::equal(id,entity(1))||!bridge::equal(vehicle,entity(2)))return sdk::Result::not_found;
            ++f.attach_calls;return f.attach_result;};
        api.detach_character=[](void* p,sdk::EntityId id,sdk::Vector3,float,float) noexcept {
            auto& f=*static_cast<FakeHost*>(p);if(!bridge::equal(id,entity(1)))return sdk::Result::not_found;++f.detach_calls;return f.detach_result;};
        api.control_vehicle=[](void* p,sdk::EntityId id,float t,float s,float b) noexcept {
            auto& f=*static_cast<FakeHost*>(p);if(!bridge::equal(id,entity(2))||t!=0||s!=0||b!=1)return sdk::Result::invalid_argument;
            ++f.drive_calls;return f.neutral_result;};
        api.read_animation=[](void* p,sdk::EntityId id,sdk::AnimationSnapshot* out) noexcept {
            auto& f=*static_cast<FakeHost*>(p);if(!f.animation_available||!bridge::equal(id,entity(1)))return sdk::Result::no_animation;*out=f.anim;return sdk::Result::success;};
        api.control_animation=[](void* p,sdk::EntityId id,std::uint32_t clip,float rate,std::uint32_t playing,std::uint32_t loop,std::uint32_t restart) noexcept {
            auto& f=*static_cast<FakeHost*>(p);if(!bridge::equal(id,entity(1)))return sdk::Result::not_found;
            ++f.animation_calls;f.restarts+=restart;f.anim.clip=clip;f.anim.rate=rate;f.anim.playing=playing;f.anim.looping=loop;return sdk::Result::success;};
        api.control_animation_mix=[](void* p,sdk::EntityId id,std::uint32_t low,std::uint32_t full,float weight,float rate) noexcept {
            auto& f=*static_cast<FakeHost*>(p);if(!bridge::equal(id,entity(1))||low!=8||full!=9)return sdk::Result::invalid_argument;
            ++f.mix_calls;f.mix_weight=weight;f.mix_rate=rate;return sdk::Result::success;};
        api.set_camera_pose=[](void* p,sdk::EntityId id,const sdk::CameraPose*) noexcept {
            auto& f=*static_cast<FakeHost*>(p);if(!bridge::equal(id,entity(3)))return sdk::Result::no_camera;++f.camera_calls;return sdk::Result::success;};
        api.set_camera_lens=[](void* p,sdk::EntityId id,const sdk::CameraLens*) noexcept {
            auto& f=*static_cast<FakeHost*>(p);if(!bridge::equal(id,entity(3)))return sdk::Result::no_camera;++f.lens_calls;return sdk::Result::success;};
        api.read_audio_program=[](void* p,sdk::EntityId id,sdk::AudioProgramSnapshot* out) noexcept {
            auto& f=*static_cast<FakeHost*>(p);++f.radio_calls;if(!f.radio_available||!bridge::equal(id,entity(4)))return sdk::Result::no_audio;
            out->cue_count=2;out->program_frame=44;out->cycle_frames=f.radio_malformed?0:100;return sdk::Result::success;};
    }
    void mount(){attachment.attached=1;attachment.carrier=entity(2);character.ground_state=sdk::CharacterGroundState::unsupported;}
};
static bridge::VehicleBinding fixture_binding(){
    bridge::VehicleBinding b;b.vehicle=entity(2);b.reach=1;b.exit_speed=1;b.exit_drop=0.1F;return b;
}
void test_actual_header_observation(){
    FakeHost f;sdk::Context ctx(&f.api);f.character.velocity={1,-0.2F,3};
    auto obs=bridge::observe(ctx,entity(1),true);CHECK(obs.game.available&&obs.game.vehicle_candidate&&obs.game.support==Support::walkable);
    CHECK(obs.game.measured_velocity.x==1&&obs.game.measured_velocity.z==3&&obs.game.vertical_velocity==-0.2F);
    f.character.ground_state=sdk::CharacterGroundState::steep_ground;obs=bridge::observe(ctx,entity(1),false);CHECK(obs.game.support==Support::steep);
    f.attachment_read=sdk::Result::unavailable;CHECK(!bridge::observe(ctx,entity(1),true).game.available);
    f.attachment_read=sdk::Result::success;f.character.size=0;CHECK(!bridge::observe(ctx,entity(1),true).game.available);
    f.character.size=sizeof(sdk::CharacterSnapshot);f.attachment.size=0;CHECK(!bridge::observe(ctx,entity(1),true).game.available);
    f.attachment.size=sizeof(sdk::CharacterAttachmentSnapshot);f.mount();f.vehicle_size=0;CHECK(!bridge::observe(ctx,entity(1),true).game.available);
    f.vehicle_size=sizeof(sdk::VehicleSnapshot);f.valid_vehicle=false;CHECK(!bridge::observe(ctx,entity(1),true).game.available);
}
void test_not_grounded_only_movement_retry(){
    FakeHost f;sdk::Context ctx(&f.api);auto obs=bridge::observe(ctx,entity(1),false);Locomotion c;
    InputFrame i;i.move={1,0};i.hop_pressed=true;auto intent=c.step(i,obs.game);
    f.first_command=sdk::Result::not_grounded;auto receipt=bridge::apply(ctx,obs,intent);
    CHECK(receipt.character_attempted&&receipt.character==sdk::Result::not_grounded&&receipt.movement_retry&&receipt.retry==sdk::Result::success);
    CHECK(f.char_calls==2&&f.jumps[0]>0&&f.jumps[1]==0&&f.last_horizontal.y==0);
    FakeHost blocked;sdk::Context ctx2(&blocked.api);blocked.first_command=sdk::Result::blocked;
    receipt=bridge::apply(ctx2,obs,intent);CHECK(!receipt.movement_retry&&blocked.char_calls==1);
}
void test_attachment_receipt_no_optimistic_state(){
    FakeHost f;sdk::Context ctx(&f.api);auto obs=bridge::observe(ctx,entity(1),true);Locomotion c;InputFrame i;i.interact_pressed=true;
    auto intent=c.step(i,obs.game);auto receipt=bridge::apply(ctx,obs,intent,fixture_binding());
    CHECK(receipt.mount_attempted&&receipt.mount==sdk::Result::blocked&&f.attach_calls==1&&f.char_calls==0);
    CHECK(!bridge::observe(ctx,entity(1),true).game.attached);
    f.mount();obs=bridge::observe(ctx,entity(1),false);auto driving=c.step({},obs.game);
    CHECK(bridge::route_existing_vehicle_controls(obs,driving));receipt=bridge::apply(ctx,obs,driving);CHECK(!receipt.character_attempted&&f.drive_calls==0);
    intent=c.step(i,obs.game);receipt=bridge::apply(ctx,obs,intent,fixture_binding());
    CHECK(receipt.vehicle_neutral_attempted&&receipt.mount_attempted&&receipt.mount==sdk::Result::blocked&&f.detach_calls==1&&f.drive_calls==1);
    CHECK(bridge::observe(ctx,entity(1),false).game.attached&&!bridge::route_existing_vehicle_controls(obs,intent));
    auto wrong=fixture_binding();wrong.vehicle=entity(6);receipt=bridge::apply(ctx,obs,intent,wrong);CHECK(!receipt.mount_attempted);
    f.neutral_result=sdk::Result::blocked;receipt=bridge::apply(ctx,obs,intent,fixture_binding());CHECK(!receipt.mount_attempted);
}
void test_absent_sdk_and_bad_binding(){
    FakeHost f;f.api.size=static_cast<std::uint32_t>(offsetof(sdk::HostApi,read_character_attachment));sdk::Context ctx(&f.api);
    auto obs=bridge::observe(ctx,entity(1),true);CHECK(!obs.game.available);
    Locomotion c;InputFrame i;i.interact_pressed=true;CHECK(!bridge::apply(ctx,obs,c.step(i,obs.game),fixture_binding()).mount_attempted);
    f.api.size=sizeof(sdk::HostApi);obs=bridge::observe(ctx,entity(1),true);auto intent=c.step(i,obs.game);
    CHECK(!bridge::apply(ctx,obs,intent,bridge::VehicleBinding{}).mount_attempted);
    CHECK(!bridge::apply(ctx,obs,intent,std::nullopt).mount_attempted);
}
void test_animation_not_restarted_each_tick(){
    FakeHost f;sdk::Context ctx(&f.api);auto obs=bridge::observe(ctx,entity(1),false);bridge::AnimationRouter router;
    auto a=router.apply(ctx,obs,MotionCue::landing,{true,7,1,false});CHECK(a.attempted&&a.result==sdk::Result::success&&f.restarts==1);
    f.anim.playing=0; // host completed one-shot cue
    a=router.apply(ctx,obs,MotionCue::landing,{true,7,1,false});CHECK(!a.attempted&&f.animation_calls==1);
    a=router.apply(ctx,obs,MotionCue::gather,{true,8,1,true});CHECK(a.attempted&&f.restarts==2);
    a=router.apply(ctx,obs,MotionCue::gather,{});CHECK(!a.attempted&&f.animation_calls==2);
    f.anim.size=0;a=router.apply(ctx,obs,MotionCue::gather,{true,8,1,true});CHECK(!a.attempted);f.anim.size=sizeof(sdk::AnimationSnapshot);
    f.animation_available=false;a=router.apply(ctx,obs,MotionCue::gather,{true,8,1,true});CHECK(!a.attempted);
}
void test_authored_hop_clip_continuity(){
    FakeHost f;sdk::Context ctx(&f.api);auto obs=bridge::observe(ctx,entity(1),false);bridge::AnimationRouter router;
    ClipBinding hop{true,11,1,false,1,1};
    CHECK(router.apply(ctx,obs,MotionCue::takeoff,hop).attempted&&f.restarts==1);
    CHECK(!router.apply(ctx,obs,MotionCue::ascending,hop).attempted);
    CHECK(!router.apply(ctx,obs,MotionCue::descending,hop).attempted);
    CHECK(!router.apply(ctx,obs,MotionCue::landing,hop).attempted&&f.restarts==1);
    hop.playback_instance=2;CHECK(router.apply(ctx,obs,MotionCue::takeoff,hop).attempted&&f.restarts==2);
}
void test_verified_static_mix_only(){
    FakeHost f;sdk::Context ctx(&f.api);auto obs=bridge::observe(ctx,entity(1),false);bridge::AnimationRouter router;
    CHECK(!router.apply_charge_mix(ctx,obs,{false,8,9},0.5F).attempted);
    CHECK(!router.apply_charge_mix(ctx,obs,{true,8,9},1.2F).attempted);
    for(float fraction:{0.0F,0.5F,1.0F}){auto r=router.apply_charge_mix(ctx,obs,{true,8,9},fraction);CHECK(r.attempted&&r.result==sdk::Result::success&&f.mix_weight==fraction&&f.mix_rate==0);}
    CHECK(f.mix_calls==3&&f.restarts==0);
    CHECK(router.apply(ctx,obs,MotionCue::kick_windup,{true,10,1,false,2,1}).attempted&&f.restarts==1);
}
void test_camera_uses_only_matching_real_rig(){
    FakeHost f;sdk::Context ctx(&f.api);auto obs=bridge::observe(ctx,entity(1),false);Locomotion c;
    InputFrame i;i.camera_pressed=true;auto intent=c.step(i,obs.game);bridge::CameraFrame frame{};
    frame.camera=entity(3);frame.mode=intent.camera;frame.anchor=CameraAnchor::carrier;
    CHECK(!bridge::apply_camera(ctx,obs,intent,frame).pose_attempted);
    frame.anchor=CameraAnchor::character;frame.lens=sdk::CameraLens{};auto r=bridge::apply_camera(ctx,obs,intent,frame);
    CHECK(r.pose_attempted&&r.lens_attempted&&r.pose==sdk::Result::success&&f.camera_calls==1&&f.lens_calls==1);
    frame.mode=CameraMode::third_person;CHECK(!bridge::apply_camera(ctx,obs,intent,frame).pose_attempted);
}
void test_radio_program_optional_read_only(){
    FakeHost f;sdk::Context ctx(&f.api);auto r=bridge::observe_existing_radio(ctx,entity(4));
    CHECK(r.available&&r.program.cue_count==2&&r.program.program_frame==44&&f.radio_calls==1);
    f.radio_malformed=true;CHECK(!bridge::observe_existing_radio(ctx,entity(4)).available);
    f.radio_available=false;CHECK(!bridge::observe_existing_radio(ctx,entity(4)).available);
    f.api.size=static_cast<std::uint32_t>(offsetof(sdk::HostApi,read_audio_program));
    CHECK(!bridge::observe_existing_radio(ctx,entity(4)).available&&f.radio_calls==3);
}
int main(){
    const std::array tests={test_actual_header_observation,test_not_grounded_only_movement_retry,test_attachment_receipt_no_optimistic_state,
        test_absent_sdk_and_bad_binding,test_animation_not_restarted_each_tick,test_authored_hop_clip_continuity,test_verified_static_mix_only,test_camera_uses_only_matching_real_rig,test_radio_program_optional_read_only};
    unsigned count=0;for(auto test:tests){try{test();++count;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
    std::cout<<count<<" VICE SDK bridge mock cases passed (actual header, synthetic host, no engine/scene execution)\n";
}
