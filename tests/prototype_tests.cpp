#include <palmetto/arcade_reactions.hpp>
#include <palmetto/rig_profile.hpp>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>
using namespace palmetto;
#define CHECK(x) do { if(!(x))throw std::runtime_error(std::string(__func__)+":"+std::to_string(__LINE__)+" " #x); } while(false)
static CharacterObservation ground(Planar v={}){
    CharacterObservation s;s.available=true;s.support=Support::walkable;s.measured_velocity=v;return s;
}
static InputFrame move(float x=1,float z=0,bool sprint=false){InputFrame i;i.move={x,z};i.sprint=sprint;i.analog_control=true;return i;}
static bool near(float a,float b,float tolerance=0.0001F){return std::abs(a-b)<=tolerance;}
void test_input_edges_and_focus(){
    InputLatch latch;latch.button(Button::hop,true);latch.button(Button::hop,false);latch.button(Button::camera,true);
    latch.button(Button::camera,true,true);auto i=latch.consume();CHECK(i.hop_pressed&&i.camera_pressed);
    CHECK(!latch.consume().camera_pressed);latch.button(Button::camera,true);CHECK(!latch.consume().camera_pressed);
    latch.button(Button::camera,false);latch.button(Button::camera,true);CHECK(latch.consume().camera_pressed);
    latch.movement({1,1},true,true,true,true);i=latch.consume();CHECK(i.analog_control&&i.jog);
    latch.button(Button::kick,true);latch.focus(false);i=latch.consume();
    CHECK(!i.focused&&!i.kick_pressed&&!i.tail_brace&&!i.analog_control&&!i.jog&&magnitude(i.move)==0);
    latch.button(Button::interact,true);latch.focus(true);CHECK(!latch.consume().interact_pressed);
    latch.button(Button::interact,true,true);CHECK(!latch.consume().interact_pressed);
    latch.button(Button::interact,true);CHECK(latch.consume().interact_pressed);
}
void test_acceleration_and_speed_cap(){
    Locomotion c;auto s=ground();auto i=move(1,1);auto o=c.step(i,s);
    CHECK(o.send_character&&o.owner==ControlOwner::character);CHECK(near(magnitude(o.desired),5*tick_seconds));
    CHECK(o.jump_speed==0&&o.cue==MotionCue::idle);unsigned jumps=0;
    for(unsigned k=0;k<360;++k){auto prev=o.desired;s.measured_velocity=prev;o=c.step(i,s);
        CHECK(magnitude(o.desired)<=2.43001F);
        CHECK(magnitude({o.desired.x-prev.x,o.desired.z-prev.z})<=5*tick_seconds+0.00001F);jumps+=o.jump_speed>0;}
    CHECK(near(magnitude(o.desired),2.43F)&&jumps==0&&o.cue==MotionCue::gather);
    for(unsigned k=0;k<240;++k){s.measured_velocity=o.desired;o=c.step(move(1,1,true),s);CHECK(o.jump_speed==0);}
    CHECK(near(magnitude(o.desired),4.10F));CHECK(near(o.desired.x,o.desired.z));
    // Exact human walk/jog/sprint and support-relative reversal semantics.
    auto keyboard=move();keyboard.analog_control=false;s=ground();
    auto k=c.step(keyboard,s);CHECK(near(k.desired.x,3.15F*tick_seconds));
    for(unsigned n=0;n<120;++n){s.measured_velocity=k.desired;k=c.step(keyboard,s);}
    CHECK(near(k.desired.x,1.28F));keyboard.jog=true;
    for(unsigned n=0;n<120;++n){s.measured_velocity=k.desired;k=c.step(keyboard,s);}
    CHECK(near(k.desired.x,2.43F));
    auto reverse=move(-1,0);s=ground({2.43F,0});auto turn=c.step(reverse,s);
    CHECK(near(turn.desired.x,2.43F-7.F*tick_seconds));
    auto release=c.step({},s);CHECK(near(release.desired.x,2.43F-5.2F*tick_seconds));
}
void test_grounded_gait_requires_motion_no_auto_jump(){
    Locomotion c;auto s=ground();auto full=move();auto first=c.step(full,s);
    // Running into a blocked wall cannot accumulate fictitious speed or visually hop.
    for(unsigned k=0;k<240;++k){auto o=c.step(full,s);CHECK(o.desired==first.desired&&o.cue==MotionCue::idle&&o.jump_speed==0);}
    s.measured_velocity={.13F,0};auto o=c.step(full,s);CHECK(o.cue==MotionCue::gather);
    s.measured_velocity={.09F,0};o=c.step({},s);CHECK(o.cue==MotionCue::gather);
    s.measured_velocity={.06F,0};CHECK(c.step({},s).cue==MotionCue::idle);
    s.measured_velocity={1,0};CHECK(c.step(full,s).cue==MotionCue::gather);
    full.focused=false;CHECK(c.step(full,s).cue==MotionCue::idle);
}
void test_nonfinite_and_large_input(){
    Locomotion c;auto s=ground();auto i=move(std::numeric_limits<float>::infinity(),1);
    CHECK(magnitude(c.step(i,s).desired)==0);
    i=move(std::numeric_limits<float>::max(),std::numeric_limits<float>::max());
    auto out=c.step(i,s);CHECK(finite(out.desired)&&near(magnitude(out.desired),5*tick_seconds));
    s.measured_velocity.x=std::numeric_limits<float>::quiet_NaN();out=c.step(i,s);
    CHECK(!out.send_character&&out.owner==ControlOwner::none&&out.anchor==CameraAnchor::unavailable);
}
void test_manual_hop_no_false_takeoff_or_repeat(){
    Locomotion c;auto s=ground();InputFrame i;i.hop_pressed=true;
    auto o=c.step(i,s);CHECK(o.jump_speed==4.1F&&o.cue!=MotionCue::takeoff);
    // Host rejected/no pending: no fake ascent and no instant spam.
    for(unsigned k=0;k<11;++k){o=c.step(i,s);CHECK(o.jump_speed==0&&o.cue!=MotionCue::takeoff);}
    s.pending_jump_speed=4.1F;o=c.step(i,s);CHECK(o.jump_speed==0&&o.cue==MotionCue::takeoff);
    s.pending_jump_speed=0;s.vertical_velocity=1.0F;o=c.step(i,s);CHECK(o.jump_speed==0&&o.cue==MotionCue::takeoff);
}
void test_air_controls_no_air_jump(){
    Locomotion c;auto s=ground();auto i=move();i.hop_pressed=true;auto o=c.step(i,s);CHECK(o.jump_speed>0);
    s.support=Support::airborne;s.vertical_velocity=3.0F;i.move={0,1};auto prev=o.desired;s.measured_velocity=prev;o=c.step(i,s);
    CHECK(o.jump_speed==0&&o.cue==MotionCue::ascending);
    CHECK(magnitude({o.desired.x-prev.x,o.desired.z-prev.z})<=4*tick_seconds+0.00001F);
    s.vertical_velocity=-3;o=c.step(i,s);CHECK(o.jump_speed==0&&o.cue==MotionCue::descending);
    s.support=Support::steep;o=c.step(i,s);CHECK(o.jump_speed==0&&!o.landed);
}
void test_landing_and_buffered_hop(){
    Locomotion c;auto s=ground();(void)c.step({},s);
    s.support=Support::airborne;s.vertical_velocity=-4;InputFrame i;i.hop_pressed=true;
    CHECK(c.step(i,s).jump_speed==0);s=ground();auto o=c.step({},s);CHECK(o.landed&&o.cue==MotionCue::landing&&o.jump_speed==0);
    bool fired=false;for(unsigned k=0;k<23;++k){o=c.step({},s);CHECK(!o.landed);if(o.jump_speed>0)fired=true;}
    CHECK(fired); // explicit landing input survives expected short recovery
    Locomotion steep;s=ground();s.support=Support::steep;s.vertical_velocity=-1;(void)steep.step({},s);
    CHECK(!steep.step({},ground()).landed);
}
void test_tail_brace_deceleration_and_invalid_support(){
    Locomotion c;auto s=ground({2.43F,0});auto i=move();auto o=c.step(i,s);CHECK(near(o.desired.x,2.43F));
    i.tail_brace=true;i.hop_pressed=true;auto prev=o.desired;o=c.step(i,s);
    CHECK(o.tail_braced&&o.cue==MotionCue::tail_brace&&o.jump_speed==0);
    CHECK(near(magnitude({o.desired.x-prev.x,o.desired.z-prev.z}),24*tick_seconds));
    for(unsigned k=0;k<70;++k){s.measured_velocity=o.desired;o=c.step(i,s);}
    CHECK(magnitude(o.desired)<0.0001F);
    s.support=Support::airborne;s.vertical_velocity=-1;o=c.step(i,s);CHECK(!o.tail_braced&&o.jump_speed==0);
}
void test_camera_modes_and_focus(){
    Locomotion c;auto s=ground();InputFrame i;i.camera_pressed=true;auto o=c.step(i,s);
    CHECK(o.camera==CameraMode::first_person&&o.camera_changed&&o.anchor==CameraAnchor::character);
    o=c.step({},s);CHECK(!o.camera_changed&&o.camera==CameraMode::first_person);
    s.attached=true;o=c.step({},s);CHECK(o.anchor==CameraAnchor::carrier&&o.camera==CameraMode::first_person);
    i.focused=false;o=c.step(i,s);CHECK(!o.camera_changed&&o.camera==CameraMode::first_person&&o.neutral_vehicle);
    i.focused=true;o=c.step(i,s);CHECK(o.camera==CameraMode::third_person&&o.camera_changed);
}
void test_mount_engine_authority(){
    Locomotion c;auto s=ground();s.vehicle_candidate=true;InputFrame i;i.interact_pressed=i.hop_pressed=true;
    auto o=c.step(i,s);CHECK(o.mount==MountIntent::enter&&!o.send_character&&o.jump_speed==0);
    // Rejection: next snapshot still unseated. Neither camera nor drive route changes.
    o=c.step({},s);CHECK(o.owner==ControlOwner::character&&o.anchor==CameraAnchor::character&&o.send_character);
    s.attached=true;s.support=Support::unsupported;o=c.step(move(),s);
    CHECK(o.owner==ControlOwner::vehicle&&!o.send_character&&o.jump_speed==0&&o.cue==MotionCue::seated);
    o=c.step(i,s);CHECK(o.mount==MountIntent::exit&&o.neutral_vehicle&&!o.send_character);
    o=c.step({},s);CHECK(o.owner==ControlOwner::vehicle); // blocked exit stays carried
    s=ground({2,0});o=c.step(move(),s);CHECK(o.owner==ControlOwner::character&&o.send_character&&!o.landed&&o.desired.x>=2);
}
void test_mount_rejects_ineligible(){
    Locomotion c;InputFrame i;i.interact_pressed=true;auto s=ground();
    CHECK(c.step(i,s).mount==MountIntent::none);
    s.vehicle_candidate=true;s.support=Support::airborne;CHECK(c.step(i,s).mount==MountIntent::none);
    s=ground({4,0});s.vehicle_candidate=true;CHECK(c.step(i,s).mount==MountIntent::none);
    s=ground();s.vehicle_candidate=true;s.pending_jump_speed=1;CHECK(c.step(i,s).mount==MountIntent::none);
    i.focused=false;s.pending_jump_speed=0;CHECK(c.step(i,s).mount==MountIntent::none);
}
void test_loss_of_observation_and_focus(){
    Locomotion c;auto s=ground({3,0});auto o=c.step(move(),s);CHECK(magnitude(o.desired)>2);
    InputFrame i=move();i.focused=false;i.hop_pressed=i.interact_pressed=true;o=c.step(i,s);
    CHECK(o.send_character&&magnitude(o.desired)==0&&o.jump_speed==0&&o.mount==MountIntent::none);
    s.support=Support::airborne;s.vertical_velocity=-4;(void)c.step({},s);s.available=false;
    o=c.step({},s);CHECK(!o.send_character);o=c.step({},ground());CHECK(!o.landed);
}
void test_parameters(){
    for(unsigned k=0;k<4;++k){Parameters p;if(k==0)p.hop_speed=-1;if(k==1)p.air_acceleration=100;if(k==2)p.landing_min_ticks=121;
        if(k==3){p.cruise_speed=std::numeric_limits<float>::quiet_NaN();}
        bool refused=false;
        try{Locomotion c(p);(void)c;}catch(const std::invalid_argument&){refused=true;}CHECK(refused);}
}
void test_stylized_one_overlap_and_no_repeat(){
    PrototypeSession c;InputFrame i;i.tail_brace=true;i.kick_pressed=true;auto s=ground();
    NpcOverlaps npcs{};npcs[0]={8,true,true};npcs[1]={3,true,true};npcs[2]={3,true,true};npcs[3]={1,false,true};
    auto o=c.step(i,s,npcs);CHECK(o.kick.phase==KickPhase::windup&&o.kick.lock_motion&&o.movement.cue==MotionCue::kick_windup);
    unsigned hits=0;ReactionEvent event{};
    for(unsigned n=0;n<31;++n){o=c.step({},s,npcs);if(o.kick.reaction){++hits;event=*o.kick.reaction;CHECK(o.movement.cue==MotionCue::kick_accent);}}
    CHECK(hits==1&&event.target==3&&event.sequence==1);
    NpcReaction npc(3);CHECK(npc.apply(event));CHECK(!npc.apply(event));CHECK(npc.phase()==NpcReactionPhase::stagger);
    CHECK(!npc.apply({2,3})); // consumed while busy, cannot replay after recovery
    for(unsigned n=0;n<18;++n){(void)npc.step();}
    CHECK(npc.phase()==NpcReactionPhase::flee);
    for(unsigned n=0;n<120;++n){(void)npc.step();}
    CHECK(npc.phase()==NpcReactionPhase::recover);
    for(unsigned n=0;n<24;++n){(void)npc.step();}
    CHECK(npc.phase()==NpcReactionPhase::normal);
    CHECK(!npc.apply(event)&&!npc.apply({2,3})&&!npc.apply({3,8}));CHECK(npc.apply({3,3}));
}
void test_kick_cancels_and_mount_priority(){
    PrototypeSession c;auto s=ground();InputFrame i;i.tail_brace=true;i.kick_pressed=true;
    CHECK(c.step(i,s).kick.phase==KickPhase::windup);
    NpcOverlaps overlaps{};overlaps[0]={1,true,true};s.support=Support::airborne;
    auto o=c.step({},s,overlaps);CHECK(o.kick.phase==KickPhase::idle&&!o.kick.reaction);
    s=ground();for(unsigned n=0;n<40;++n)CHECK(!c.step({},s,overlaps).kick.reaction);
    i.interact_pressed=true;s.vehicle_candidate=true;o=c.step(i,s,overlaps);
    CHECK(o.kick.phase==KickPhase::idle&&o.movement.mount==MountIntent::enter);
    s.attached=true;s.support=Support::unsupported;i.interact_pressed=false;o=c.step(i,s,overlaps);
    CHECK(o.kick.phase==KickPhase::idle&&o.movement.owner==ControlOwner::vehicle);
}
void test_overlap_conflicts_and_no_target(){
    ArcadeKick kick;NpcOverlaps overlaps{};overlaps[0]={1,true,true};overlaps[1]={1,true,false};overlaps[2]={4,true,true};
    (void)kick.step(true,true,true,overlaps);KickIntent out;
    for(unsigned k=0;k<8;++k)out=kick.step(true,false,false,overlaps);
    CHECK(out.phase==KickPhase::accent&&out.reaction&&out.reaction->target==4);
    ArcadeKick nohit;(void)nohit.step(true,true,true,{});for(unsigned k=0;k<8;++k)out=nohit.step(true,false,false,{});
    CHECK(out.phase==KickPhase::accent&&!out.reaction);
}
void test_cooked_clip_catalog_and_continuity(){
    std::array<NamedClip,6> clips={NamedClip{"Hop_Fast",19,0.5},NamedClip{"Tail_Kick",4,2.5},NamedClip{"Idle",0,3},NamedClip{"Lean_Back",27,3},NamedClip{"Hop",13,0.6},NamedClip{"Box",8,2.8}};
    auto profile=CandidateRigProfile::from_cooked_catalog(clips);CHECK(profile&&profile->kick_duration_seconds()==2.5);
    auto binding=profile->select(MotionCue::takeoff,0.2F);CHECK(binding.configured&&binding.clip==13&&binding.continuity_group==1);
    const auto first=binding.playback_instance;
    for(auto cue:{MotionCue::ascending,MotionCue::descending,MotionCue::landing}){
        binding=profile->select(cue,1);CHECK(binding.clip==13&&binding.playback_instance==first);
    }
    binding=profile->select(MotionCue::takeoff,0.9F);CHECK(binding.clip==19&&binding.playback_instance!=first);
    CHECK(profile->select(MotionCue::idle,0).clip==0);
    CHECK(!profile->select(MotionCue::seated,0).configured);
    CHECK(!profile->select(MotionCue::landing,0).configured);
    CHECK(!profile->select(MotionCue::landing,0).configured);
    binding=profile->select(MotionCue::kick_windup,0);const auto kick=binding.playback_instance;CHECK(binding.clip==4);
    binding=profile->select(MotionCue::kick_accent,0);CHECK(binding.clip==4&&binding.playback_instance==kick);
    binding=profile->select(MotionCue::kick_recover,0);CHECK(binding.clip==4&&binding.playback_instance==kick);
    auto duplicate=clips;duplicate[0].index=0;CHECK(!CandidateRigProfile::from_cooked_catalog(duplicate));
    auto missing=clips;missing[1].name="other";CHECK(!CandidateRigProfile::from_cooked_catalog(missing));
    auto ambiguous=clips;ambiguous[5].name="Idle";CHECK(!CandidateRigProfile::from_cooked_catalog(ambiguous));
    auto invalid=clips;invalid[1].duration_seconds=0;CHECK(!CandidateRigProfile::from_cooked_catalog(invalid));
}
void test_grounded_visual_hop_loop_and_manual_jump(){
    std::array<NamedClip,9> clips={NamedClip{"Idle",3,3},NamedClip{"Hop",1,.60},NamedClip{"Hop_Fast",2,.4667},
        NamedClip{"Lean_Back",9,3},NamedClip{"Tail_Kick",5,2.5},NamedClip{"Box",0,2.8},
        NamedClip{"Walk",11,1.4667},NamedClip{"Travel_Hop",25,.60},NamedClip{"Travel_Hop_Fast",26,.4667}};
    auto p=CandidateRigProfile::from_cooked_catalog(clips);CHECK(p&&p->grounded_travel_ready());
    auto gait=p->select(MotionCue::gather,.30F);CHECK(gait.clip==25&&gait.looping&&gait.continuity_group==7&&gait.rate>0&&gait.rate<1);
    auto continued=p->select(MotionCue::gather,.58F);CHECK(continued.clip==25&&continued.playback_instance==gait.playback_instance&&continued.looping);
    auto sprint=p->select(MotionCue::gather,.8F);CHECK(sprint.clip==26&&sprint.looping);
    CHECK(p->select(MotionCue::gather,.65F).clip==26);CHECK(p->select(MotionCue::gather,.60F).clip==25);
    auto jump=p->select(MotionCue::takeoff,.95F);CHECK(jump.clip==2&&!jump.looping&&jump.continuity_group==1);
    auto land=p->select(MotionCue::landing,.2F);CHECK(land.clip==2&&land.playback_instance==jump.playback_instance);
    CHECK(p->select(MotionCue::gather,.4F).clip==25);
    CHECK(p->select(MotionCue::idle,.0F).clip==3);
    CHECK(p->select(MotionCue::kick_windup,.9F).clip==5);
    clips.back().name="Not_Ready";p=CandidateRigProfile::from_cooked_catalog(clips);
    CHECK(p&&!p->grounded_travel_ready()&&p->select(MotionCue::gather,.8F).clip==11);
}
void test_optional_static_charge_and_quick_variants(){
    std::array<NamedClip,11> catalog={NamedClip{"Idle",3,3},NamedClip{"Hop",1,.6},NamedClip{"Hop_Fast",2,.45},NamedClip{"Lean_Back",9,3},NamedClip{"Tail_Kick",5,2.5},NamedClip{"Box",0,2.8},
        NamedClip{"Tail_Kick_Anticipate_Low",32,.25},NamedClip{"Tail_Kick_Anticipate_Full",31,.25},NamedClip{"Tail_Kick_Tap",40,1.0},NamedClip{"Tail_Kick_Release",41,1.12},NamedClip{"Box_Quick",42,.74}};
    auto p=CandidateRigProfile::from_cooked_catalog(catalog);CHECK(p&&!p->charge_blend(false).configured);
    auto blend=p->charge_blend(true);CHECK(blend.configured&&blend.low==32&&blend.full==31);
    auto clip=p->select(MotionCue::kick_windup,0,0);CHECK(clip.clip==40);const auto tap=clip.playback_instance;
    clip=p->select(MotionCue::kick_accent,0,1);CHECK(clip.clip==40&&clip.playback_instance==tap);
    (void)p->select(MotionCue::idle,0);clip=p->select(MotionCue::kick_windup,0,0.8F);CHECK(clip.clip==41);
    (void)p->select(MotionCue::idle,0);clip=p->select(MotionCue::box_windup,0);CHECK(clip.clip==42);
    catalog[7].duration_seconds=.5;p=CandidateRigProfile::from_cooked_catalog(catalog);CHECK(p&&!p->charge_blend(true).configured);
}
void test_configurable_comic_timing(){
    ArcadeKick kick({2,3,9});NpcOverlaps overlap{};overlap[0]={1,true,true};
    CHECK(kick.step(true,true,true,overlap).phase==KickPhase::windup);
    CHECK(kick.step(true,true,false,overlap).phase==KickPhase::windup);
    CHECK(kick.step(true,true,false,overlap).reaction.has_value());
    bool refused=false;try{ArcadeKick invalid({3,10,5});(void)invalid;}catch(const std::invalid_argument&){refused=true;}
    CHECK(refused);
    CHECK(!timing_from_reviewed_clip(2.5,std::nullopt));
    CHECK(!timing_from_reviewed_clip(2.5,2.5));
    const auto synthetic=timing_from_reviewed_clip(2.5,1.1,12); // invented test marker, not an actual asset receipt
    CHECK(synthetic&&synthetic->windup_ticks==132&&synthetic->recovery_ticks==167&&synthetic->cycle_cooldown==312);
}
void test_deterministic_replay(){
    PrototypeSession a,b;NpcOverlaps overlaps{};overlaps[0]={9,true,true};
    for(unsigned k=0;k<600;++k){
        auto s=ground({static_cast<float>(k%7),0});InputFrame i=move(k%30<15?1:-1,0.25F,k%50<25);
        i.hop_pressed=k%43==0;i.camera_pressed=k%87==0;i.tail_brace=k%89<13;i.kick_pressed=k%89==0;
        if(k%100>30&&k%100<65){s.support=Support::airborne;s.vertical_velocity=k%100<48?2:-3;}
        if(k%100>85){s.attached=true;s.support=Support::unsupported;}
        auto x=a.step(i,s,overlaps),y=b.step(i,s,overlaps);
        CHECK(x.movement.owner==y.movement.owner&&x.movement.desired==y.movement.desired&&x.movement.jump_speed==y.movement.jump_speed);
        CHECK(x.movement.camera==y.movement.camera&&x.movement.cue==y.movement.cue&&x.kick.phase==y.kick.phase);
        CHECK(x.kick.reaction.has_value()==y.kick.reaction.has_value());if(x.kick.reaction)CHECK(x.kick.reaction->sequence==y.kick.reaction->sequence&&x.kick.reaction->target==y.kick.reaction->target);
    }
}
int main(){
    const std::vector<void(*)()> tests={test_input_edges_and_focus,test_acceleration_and_speed_cap,test_grounded_gait_requires_motion_no_auto_jump,test_nonfinite_and_large_input,
        test_manual_hop_no_false_takeoff_or_repeat,test_air_controls_no_air_jump,test_landing_and_buffered_hop,
        test_tail_brace_deceleration_and_invalid_support,test_camera_modes_and_focus,test_mount_engine_authority,test_mount_rejects_ineligible,
        test_loss_of_observation_and_focus,test_parameters,test_stylized_one_overlap_and_no_repeat,test_kick_cancels_and_mount_priority,
        test_overlap_conflicts_and_no_target,test_cooked_clip_catalog_and_continuity,test_grounded_visual_hop_loop_and_manual_jump,test_optional_static_charge_and_quick_variants,test_configurable_comic_timing,test_deterministic_replay};
    unsigned count=0;for(auto test:tests){try{test();++count;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
    std::cout<<count<<" prototype intent cases passed (no engine, scene or game execution)\n";
}
