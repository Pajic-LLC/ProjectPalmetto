#include <palmetto/context_controls.hpp>
#include <iostream>
#include <stdexcept>
#include <string>
#include <array>
using namespace palmetto;
#define CHECK(x) do {if(!(x))throw std::runtime_error(std::string(__func__)+":"+std::to_string(__LINE__)+" " #x);}while(false)
static CharacterObservation ground(){CharacterObservation o;o.available=true;o.support=Support::walkable;return o;}
static FocusCandidates candidates(){FocusCandidates c{};c[0]={7,{0,2},true,true};c[1]={3,{0,1},true,true};c[2]={4,{0,-1},true,true};return c;}
static NpcOverlaps overlaps(){NpcOverlaps o{};o[0]={3,true,true};o[1]={7,true,true};return o;}
static ContextActions aiming(){ContextActions i;i.focus_held=true;return i;}
static ContextIntent step(ContextSession& s,ContextActions i,CharacterObservation o=ground(),FocusCandidates c=candidates(),NpcOverlaps hits=overlaps()){
    return s.step(i,o,{0,1},c,hits);
}
void test_focus_selection_hold_release_loss(){
    FocusTracker focus;auto c=candidates();auto result=focus.step(true,true,{0,1},c);CHECK(result.target==3);
    c[0].relative={0,0.5F};CHECK(focus.step(true,true,{0,1},c).target==3);
    c[1].visible=false;CHECK(focus.step(true,true,{0,1},c).target==0);CHECK(focus.step(true,true,{0,1},c).target==0);
    CHECK(!focus.step(false,true,{0,1},c).held);CHECK(focus.step(true,true,{0,1},c).target==7);
    FocusTracker tie;c=candidates();c[0].relative={1,1};c[1].relative={-1,1};CHECK(tie.step(true,true,{0,1},c).target==3);
    FocusTracker duplicate;c[2]=c[1];CHECK(duplicate.step(true,true,{0,1},c).target==7);
}
void test_outside_focus_a_hop_and_focused_tap(){
    ContextSession s;ContextActions i;i.a_pressed=true;i.a_released=true;
    auto r=step(s,i);CHECK(r.movement.jump_speed==0&&!r.strike.reaction); // rig40: A outside focus is pace, not hop
    ContextSession hopper;ContextActions h=i;h.a_pressed=h.a_released=false;h.movement.hop_pressed=true; // ordinary X hop arrives as hop_pressed
    auto hr=step(hopper,h);CHECK(hr.movement.jump_speed>0&&hr.hint==ContextHint::on_foot);
    ContextSession focused;i.focus_held=true;r=step(focused,i);CHECK(r.movement.jump_speed==0&&r.strike.kind==StrikeKind::kick&&r.strike.strength==0);
    unsigned hits=0;for(unsigned n=0;n<40;++n){r=step(focused,aiming());if(r.strike.reaction){++hits;CHECK(r.strike.reaction->target==3&&r.strike.reaction->style==ReactionStyle::kick_soft);}}
    CHECK(hits==1);
    ContextSession empty;FocusCandidates none{};r=step(empty,i,ground(),none);CHECK(r.focus.target==0&&r.movement.jump_speed==0&&r.strike.kind==StrikeKind::none);
}
void test_charge_partial_full_overhold(){
    for(unsigned ticks:{1U,30U,96U,160U}){
        ContextSession s;auto i=aiming();i.a_pressed=i.a_held=true;auto r=step(s,i);
        CHECK(r.charging&&r.movement.cue==MotionCue::kick_charge&&r.strike.kind==StrikeKind::none);
        for(unsigned k=1;k<ticks;++k){i.a_pressed=false;r=step(s,i);CHECK(r.charging&&r.strike.kind==StrikeKind::none&&!r.strike.reaction);}
        const float expect=std::min(ticks,96U)/96.0F;CHECK(r.charge_fraction==expect);
        i.a_held=false;i.a_released=true;r=step(s,i);CHECK(!r.charging&&r.strike.kind==StrikeKind::kick&&r.strike.strength==expect);
        unsigned hits=0;for(unsigned n=0;n<80;++n){r=step(s,aiming());if(r.strike.reaction){++hits;CHECK(r.strike.reaction->strength==expect);CHECK(r.strike.reaction->style==(expect>=0.4F?ReactionStyle::kick_comic_recoil:ReactionStyle::kick_soft));}}
        CHECK(hits==1);
    }
}
void test_cancel_unresponsive_and_device_loss(){
    for(unsigned why=0;why<6;++why){
        ContextSession s;auto i=aiming();i.a_pressed=i.a_held=true;CHECK(step(s,i).charging);
        i.a_pressed=false;auto o=ground();auto c=candidates();
        if(why==0)i.focus_held=false;
        if(why==1)i.movement.focused=false;
        if(why==2)i.device_lost=true;
        if(why==3)i.active=false;
        if(why==4)o.attached=true;
        if(why==5)c[1].eligible=false;
        auto r=step(s,i,o,c);CHECK(!r.charging&&!r.strike.reaction);
        i=aiming();i.a_released=true;r=step(s,i);CHECK(!r.charging&&r.strike.kind==StrikeKind::none&&!r.strike.reaction);
    }
    ContextSession s;auto i=aiming();i.a_pressed=i.a_held=true;CHECK(step(s,i).charging);
    i=aiming();auto r=step(s,i);CHECK(!r.charging&&r.strike.kind==StrikeKind::none);i.a_released=true;
    CHECK(step(s,i).strike.kind==StrikeKind::none);
}
void test_punch_contact_queue_and_charge_priority(){
    ContextSession s;auto i=aiming();i.b_pressed=true;auto r=step(s,i);CHECK(r.strike.kind==StrikeKind::punch&&r.strike.combo==1);
    unsigned events=0;ReactionEvent last{};bool queued=false;
    for(unsigned n=0;n<80;++n){i=aiming();if(r.strike.phase==StrikePhase::recovery&&!queued){i.b_pressed=true;queued=true;}
        r=step(s,i);if(r.strike.reaction){++events;last=*r.strike.reaction;CHECK(last.style==ReactionStyle::punch_stagger);}}
    CHECK(events==2&&last.combo==2);
    ContextSession simultaneous;i=aiming();i.a_pressed=i.a_held=i.b_pressed=true;r=step(simultaneous,i);CHECK(r.charging&&r.strike.kind==StrikeKind::none);
}
void test_target_loss_after_release_no_hit(){
    ContextSession s;auto i=aiming();i.a_pressed=i.a_released=true;CHECK(step(s,i).strike.kind==StrikeKind::kick);
    auto c=candidates();c[1].visible=false;
    auto r=step(s,aiming(),ground(),c);CHECK(r.strike.kind==StrikeKind::none&&!r.strike.reaction);
    for(unsigned n=0;n<50;++n)CHECK(!step(s,aiming()).strike.reaction);
    ContextSession miss;r=step(miss,i);NpcOverlaps none{};unsigned events=0;
    for(unsigned n=0;n<40;++n){r=step(miss,aiming(),ground(),candidates(),none);events+=r.strike.reaction.has_value();}CHECK(events==0);
}
void test_npc_reaction_distinction(){
    NpcReaction p(3),k(4);CHECK(p.apply({1,3,ReactionStyle::punch_stagger,0.25F,1}));
    CHECK(k.apply({1,4,ReactionStyle::kick_comic_recoil,1,0}));CHECK(p.phase()==NpcReactionPhase::stagger&&k.phase()==NpcReactionPhase::comic_recoil);
    CHECK(k.reaction_strength()==1&&p.reaction_strength()==0.25F);
    for(unsigned n=0;n<9;++n){(void)p.step();}
    CHECK(p.accepts_reaction()&&p.apply({2,3,ReactionStyle::punch_stagger,0.25F,2}));
    CHECK(!p.apply({2,3,ReactionStyle::punch_stagger,0.25F,2}));
}
void test_authoritative_readiness_flags(){
    ContextSession s;auto i=aiming();auto o=ground();o.vehicle_candidate=true;
    auto r=step(s,i,o);CHECK(r.strike_actions_available&&!r.vehicle_entry_available);
    o.support=Support::airborne;r=step(s,i,o);CHECK(!r.strike_actions_available);
    o=ground();o.vehicle_candidate=true;r=step(s,{},o);CHECK(r.vehicle_entry_available&&!r.strike_actions_available);
    o.measured_velocity={8,0};r=step(s,{},o);CHECK(!r.vehicle_entry_available);
}
void test_gamepad_rearm_hysteresis_and_actions(){
    PadRouter pad;PadSample p;p.connected=true;p.a=true;auto r=pad.step(p,true,false,true);CHECK(!r.pad_ready&&!r.actions.a_pressed);
    p.a=false;(void)pad.step(p,true,false,true);p.lt=0.3F;p.a=p.b=true;r=pad.step(p,true,false,true);
    CHECK(r.pad_ready&&r.actions.focus_held&&r.actions.a_pressed&&r.actions.a_held&&r.actions.b_pressed);
    p.lt=0.2F;r=pad.step(p,true,false,true);CHECK(r.actions.focus_held&&!r.actions.a_pressed&&!r.actions.b_pressed);
    p.a=false;p.lt=0.1F;r=pad.step(p,true,false,true);CHECK(!r.actions.focus_held&&!r.actions.a_released); // rig40: A release is reported only inside a combat context
    p.connected=false;r=pad.step(p,true,false,true);CHECK(r.actions.device_lost&&!r.actions.a_released);
    p.connected=true;p.a=true;r=pad.step(p,true,false,true);CHECK(!r.pad_ready);
}
void test_vehicle_radio_ownership_and_cancel(){
    PadRouter pad;PadSample p;p.connected=true;(void)pad.step(p,true,true,true);
    p.lt=0.7F;p.rt=1;p.move={0.5F,0};p.a=p.b=true;auto r=pad.step(p,true,true,true);
    CHECK(!r.actions.focus_held&&!r.actions.a_pressed&&!r.actions.b_pressed&&std::abs(r.brake-(0.7F-0.045F)/0.955F)<1e-5F&&std::abs(r.throttle-(1.F-0.045F)/0.955F)<1e-5F);
    p.a=p.b=false;p.radio_hold=true;r=pad.step(p,true,true,true);CHECK(r.radio_open);
    p.b=p.y=true;r=pad.step(p,true,true,true);CHECK(r.radio_cancel&&!r.actions.b_pressed&&!r.actions.movement.interact_pressed);
    r=pad.step(p,true,true,true);CHECK(!r.radio_open&&!r.radio_confirm);
    p.radio_hold=false;r=pad.step(p,true,true,true);CHECK(!r.radio_confirm);
    p.b=p.y=false;p.radio_hold=true;r=pad.step(p,true,true,true);CHECK(r.radio_open);
    p.radio_hold=false;r=pad.step(p,true,true,true);CHECK(r.radio_confirm);
    auto o=ground();o.attached=true;ContextSession s;auto i=aiming();i.a_pressed=i.b_pressed=true;
    const auto out=step(s,i,o);CHECK(out.movement.owner==ControlOwner::vehicle&&out.strike.kind==StrikeKind::none&&out.hint==ContextHint::vehicle);
}
int main(){const std::array tests={test_focus_selection_hold_release_loss,test_outside_focus_a_hop_and_focused_tap,test_charge_partial_full_overhold,
    test_cancel_unresponsive_and_device_loss,test_punch_contact_queue_and_charge_priority,test_target_loss_after_release_no_hit,test_npc_reaction_distinction,
    test_authoritative_readiness_flags,test_gamepad_rearm_hysteresis_and_actions,test_vehicle_radio_ownership_and_cancel};
    unsigned count=0;for(auto t:tests){try{t();++count;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
    std::cout<<count<<" contextual control cases passed (synthetic device, targets and comic reactions)\n";}
