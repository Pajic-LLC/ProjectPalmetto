#include <palmetto/wardrobe.hpp>
#include <palmetto/context_controls.hpp>
#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
#include <limits>
using namespace palmetto;
using namespace palmetto::wardrobe;
#define CHECK(x) do {if(!(x))throw std::runtime_error(std::string(__func__)+":"+std::to_string(__LINE__)+" " #x);}while(false)
static ActorRef actor(NpcId id=3,std::uint64_t spawn=1,SceneId scene=10){return {scene,id,spawn};}
static Wardrobe world(){Wardrobe w(10);CHECK(w.begin_frame(1));CHECK(w.register_actor(actor()));return w;}
static AcceptedReaction event(ActorRef who,std::uint64_t seq,ReactionStyle style,FrameId frame=1,bool accepted=true){
    return {frame,who,{seq,who.id,style,style==ReactionStyle::kick_comic_recoil?1.0F:0.25F,style==ReactionStyle::punch_stagger?1U:0U},
        style==ReactionStyle::kick_comic_recoil?NpcReactionPhase::comic_recoil:NpcReactionPhase::stagger,accepted};
}
static CostumeCue cue(ActorRef a,std::uint64_t seq,FrameId frame=1,NpcReactionPhase phase=NpcReactionPhase::comic_recoil,bool exposed=true){
    return {frame,a,seq,phase,exposed};
}
static unsigned count(const Wardrobe& w,Location where){
    unsigned n=0;for(const auto& x:w.items())if(x.location==where)++n;return n;
}
static ItemRef latest(const Wardrobe& w,ItemId id){
    for(const auto& x:w.items())if(x.ref.id==id&&x.location!=Location::empty&&x.location!=Location::retired)return x.ref;
    throw std::runtime_error("unknown item");
}
static PickupObservation observation(ItemRef item,FrameId frame=1,float distance=1){return {frame,item,true,true,distance};}
static std::array<ItemRef,3> all_drop(Wardrobe& w,ActorRef a,std::uint64_t seq){
    auto r=w.on_reaction(event(a,seq,ReactionStyle::kick_comic_recoil,w.frame()));CHECK(r.applied&&r.count==2);
    auto c=w.observe_costume(cue(a,seq,w.frame()));CHECK(c.applied&&c.count==1);
    return {r.items[0],r.items[1],c.items[0]};
}
void test_light_and_soft_flair(){
    auto w=world();
    auto p=w.on_reaction(event(actor(),1,ReactionStyle::punch_stagger));CHECK(p.applied&&p.count==1);
    CHECK(w.item(p.items[0])->kind==Kind::sunglasses&&count(w,Location::npc)==2);
    auto k=w.on_reaction(event(actor(),2,ReactionStyle::kick_soft));CHECK(k.applied&&k.count==1);
    CHECK(w.item(k.items[0])->kind==Kind::bucket_hat&&count(w,Location::npc)==1);
    CHECK(!w.observe_costume(cue(actor(),2)).applied&&count(w,Location::ground)==2);
}
void test_stronger_drops_two_not_shirt(){
    auto w=world();auto r=w.on_reaction(event(actor(),1,ReactionStyle::kick_comic_recoil));
    CHECK(r.applied&&r.count==2&&count(w,Location::npc)==1);
    CHECK(w.item(r.items[0])->kind==Kind::bucket_hat&&w.item(r.items[1])->kind==Kind::sunglasses);
    CHECK(w.item(r.items[0])->origin.actor==actor()&&w.item(r.items[0])->origin.frame==1);
    CHECK(!w.observe_costume(cue(actor(),1,1,NpcReactionPhase::comic_recoil,false)).applied);
    CHECK(count(w,Location::npc)==1);
    auto shirt=w.observe_costume(cue(actor(),1));CHECK(shirt.count==1&&w.item(shirt.items[0])->kind==Kind::hawaiian_shirt);
    CHECK(!w.observe_costume(cue(actor(),1)).applied&&count(w,Location::ground)==3);
}
void test_no_duplicate_reaction_or_item(){
    auto w=world();const auto first=w.on_reaction(event(actor(),4,ReactionStyle::punch_stagger));CHECK(first.count==1);
    CHECK(!w.on_reaction(event(actor(),4,ReactionStyle::kick_comic_recoil)).applied);
    CHECK(!w.on_reaction(event(actor(),3,ReactionStyle::kick_soft)).applied);
    CHECK(w.on_reaction(event(actor(),5,ReactionStyle::punch_stagger)).count==0);
    auto heavy=w.on_reaction(event(actor(),6,ReactionStyle::kick_comic_recoil));CHECK(heavy.count==1);
    CHECK(w.item(heavy.items[0])->kind==Kind::bucket_hat);
    CHECK(w.observe_costume(cue(actor(),6)).count==1);
    CHECK(count(w,Location::ground)==3);
}
void test_rejected_and_fabricated_style_no_drop(){
    auto w=world();auto r=event(actor(),1,ReactionStyle::kick_comic_recoil,1,false);
    CHECK(!w.on_reaction(r).applied);r.accepted=true;r.event.target=99;CHECK(!w.on_reaction(r).applied);
    r.event.target=3;r.phase=NpcReactionPhase::stagger;CHECK(!w.on_reaction(r).applied);
    r.phase=NpcReactionPhase::comic_recoil;r.event.strength=std::numeric_limits<float>::quiet_NaN();CHECK(!w.on_reaction(r).applied);
    CHECK(count(w,Location::npc)==3);
    CHECK(w.on_reaction(event(actor(),1,ReactionStyle::kick_comic_recoil)).count==2);
}
void test_existing_reaction_acceptance_contract(){
    auto w=world();NpcReaction npc(3);auto r=event(actor(),1,ReactionStyle::punch_stagger);
    r.accepted=npc.apply(r.event);r.phase=npc.phase();
    CHECK(r.accepted&&w.on_reaction(r).count==1);
    r=event(actor(),2,ReactionStyle::kick_comic_recoil);r.accepted=npc.apply(r.event);r.phase=npc.phase();
    CHECK(!r.accepted&&!w.on_reaction(r).applied&&count(w,Location::ground)==1);
}
void test_actual_contextual_kick_receipt(){
    auto w=world();NpcReaction npc(3);ContextSession session;
    CharacterObservation grounded{};grounded.available=true;grounded.support=Support::walkable;
    FocusCandidates candidates{};candidates[0]={3,{0,1},true,true};NpcOverlaps overlaps{};overlaps[0]={3,true,true};
    ContextActions actions{};actions.focus_held=true;actions.a_pressed=true;actions.a_released=true;
    (void)session.step(actions,grounded,{0,1},candidates,overlaps);
    actions.a_pressed=actions.a_released=false;
    bool saw=false;
    for(FrameId f=2;f<=40;++f){CHECK(w.begin_frame(f));
        auto out=session.step(actions,grounded,{0,1},candidates,overlaps);
        if(out.strike.reaction){
            const auto reaction=*out.strike.reaction;
            CHECK(reaction.style==ReactionStyle::kick_soft&&reaction.combo==0);
            const bool accepted=npc.apply(reaction);
            auto batch=w.on_reaction({f,actor(),reaction,npc.phase(),accepted});
            CHECK(accepted&&batch.count==1&&w.item(batch.items[0])->kind==Kind::bucket_hat);
            CHECK(!saw);saw=true;
        }
    }
    CHECK(saw);
}
void test_recovery_disarms_costume_and_no_replenish(){
    auto w=world();CHECK(w.on_reaction(event(actor(),1,ReactionStyle::kick_comic_recoil)).count==2);
    CHECK(w.begin_frame(2));CHECK(w.observe_costume(cue(actor(),1,2,NpcReactionPhase::flee)).applied);
    CHECK(w.observe_costume(cue(actor(),1,2,NpcReactionPhase::comic_recoil)).count==0);
    CHECK(w.begin_frame(3));CHECK(w.observe_costume(cue(actor(),1,3,NpcReactionPhase::normal)).applied);
    CHECK(!w.register_actor(actor())&&count(w,Location::npc)==1);
    CHECK(w.on_reaction(event(actor(),2,ReactionStyle::kick_comic_recoil,3)).count==0);
    CHECK(w.observe_costume(cue(actor(),2,3)).count==1);
    CHECK(count(w,Location::ground)==3);
}
void test_stale_frame_cue_and_actor(){
    auto w=world();CHECK(w.begin_frame(2));CHECK(!w.begin_frame(1)&&!w.begin_frame(2));
    CHECK(!w.on_reaction(event(actor(),1,ReactionStyle::kick_comic_recoil,1)).applied);
    CHECK(!w.on_reaction(event(actor(3,2),1,ReactionStyle::kick_comic_recoil,2)).applied);
    CHECK(w.on_reaction(event(actor(),1,ReactionStyle::kick_comic_recoil,2)).count==2);
    CHECK(!w.observe_costume(cue(actor(),1,1)).applied&&!w.observe_costume(cue(actor(),2,2)).applied);
    CHECK(w.observe_costume(cue(actor(),1,2)).count==1);
}
void test_shirt_cue_skipped_missing_and_expiry(){
    auto skipped=world();CHECK(skipped.on_reaction(event(actor(),1,ReactionStyle::kick_comic_recoil)).count==2);
    CHECK(skipped.begin_frame(1000));CHECK(!skipped.observe_costume(cue(actor(),1,1000)).applied);
    auto missed=world();CHECK(missed.on_reaction(event(actor(),1,ReactionStyle::kick_comic_recoil)).count==2);
    CHECK(missed.begin_frame(2)&&missed.begin_frame(3));CHECK(!missed.observe_costume(cue(actor(),1,3)).applied);
    auto continuous=world();NpcReaction npc(3);auto r=event(actor(),1,ReactionStyle::kick_comic_recoil);
    r.accepted=npc.apply(r.event);r.phase=npc.phase();CHECK(continuous.on_reaction(r).count==2);
    for(FrameId f=2;f<=17;++f){CHECK(continuous.begin_frame(f));CHECK(npc.step()==NpcReactionPhase::comic_recoil);
        CHECK(!continuous.observe_costume(cue(actor(),1,f,npc.phase(),false)).applied);}
    CHECK(continuous.begin_frame(18)&&npc.step()==NpcReactionPhase::comic_recoil);
    CHECK(continuous.observe_costume(cue(actor(),1,18,npc.phase(),true)).count==1);
    auto expired=world();CHECK(expired.on_reaction(event(actor(),1,ReactionStyle::kick_comic_recoil)).count==2);
    for(FrameId f=2;f<=18;++f){CHECK(expired.begin_frame(f));(void)expired.observe_costume(cue(actor(),1,f,NpcReactionPhase::comic_recoil,false));}
    CHECK(expired.begin_frame(19));CHECK(!expired.observe_costume(cue(actor(),1,19)).applied);
}
void test_pickup_equipment_full_outfit(){
    auto w=world();const auto ids=all_drop(w,actor(),1);
    for(auto item:ids){CHECK(w.pickup(observation(item)));CHECK(!w.pickup(observation(item)));
        CHECK(w.equip(latest(w,item.id),1));}
    CHECK(w.pouch_count()==0&&count(w,Location::equipped)==3);
    CHECK(w.item(*w.equipped(Slot::head))->kind==Kind::bucket_hat);
    CHECK(w.item(*w.equipped(Slot::eyes))->kind==Kind::sunglasses);
    CHECK(w.item(*w.equipped(Slot::torso))->kind==Kind::hawaiian_shirt);
}
void test_swap_keep_and_unequip(){
    auto w=world();const auto p=all_drop(w,actor(),1);
    CHECK(w.register_actor(actor(9),{true,false,false}));
    auto hat=w.on_reaction(event(actor(9),1,ReactionStyle::kick_soft));CHECK(hat.count==1);
    CHECK(w.pickup(observation(p[0]))&&w.equip(latest(w,p[0].id),1));
    const auto old=*w.equipped(Slot::head);
    CHECK(w.pickup(observation(hat.items[0]))&&w.equip(latest(w,hat.items[0].id),1));
    CHECK(w.equipped(Slot::head)->id==hat.items[0].id&&w.item(latest(w,old.id))->location==Location::pouch);
    CHECK(!w.item(old)&&!w.unequip(old,1));
    CHECK(w.unequip(*w.equipped(Slot::head),1)&&!w.equipped(Slot::head)&&w.pouch_count()==2);
    CHECK(w.equip(latest(w,old.id),1)&&w.equipped(Slot::head)->id==old.id);
}
void test_pouch_limit_and_atomic_swap(){
    auto w=world();auto first=all_drop(w,actor(),1);CHECK(w.pickup(observation(first[0]))&&w.equip(latest(w,first[0].id),1));
    CHECK(w.pickup(observation(first[1]))&&w.pickup(observation(first[2])));
    CHECK(w.register_actor(actor(4))&&w.register_actor(actor(5)));
    const auto second=all_drop(w,actor(4),1),third=all_drop(w,actor(5),1);
    for(auto x:second)CHECK(w.pickup(observation(x)));
    CHECK(w.pickup(observation(third[0]))&&w.pouch_count()==Wardrobe::pouch_capacity);
    CHECK(!w.pickup(observation(third[1]))&&!w.unequip(*w.equipped(Slot::head),1));
    const auto old=*w.equipped(Slot::head);
    CHECK(w.equip(latest(w,second[0].id),1)&&w.pouch_count()==Wardrobe::pouch_capacity);
    CHECK(w.item(latest(w,old.id))->location==Location::pouch);
    CHECK(w.item(third[1])->location==Location::ground);
}
void test_drop_repickup_requires_fresh_revision(){
    auto w=world();auto items=all_drop(w,actor(),1);CHECK(w.pickup(observation(items[0])));
    CHECK(w.equip(latest(w,items[0].id),1));auto old=*w.equipped(Slot::head);
    CHECK(!w.drop(old,1,false)&&w.equipped(Slot::head)==old);
    CHECK(w.drop(old,1,true)&&!w.equipped(Slot::head));
    auto now=latest(w,old.id);CHECK(now.revision>old.revision&&w.item(now)->origin.source==DropSource::player);
    CHECK(!w.pickup(observation(items[0]))&&!w.pickup(observation(old)));
    CHECK(w.pickup(observation(now))&&w.pouch_count()==1);
}
void test_pickup_rejects_invalid_observations(){
    auto w=world();auto x=all_drop(w,actor(),1)[0];CHECK(w.begin_frame(2));
    auto p=observation(x,1);CHECK(!w.pickup(p));p.frame=2;p.visible=false;CHECK(!w.pickup(p));
    p.visible=true;p.in_reach=false;CHECK(!w.pickup(p));p.in_reach=true;
    p.distance=std::numeric_limits<float>::infinity();CHECK(!w.pickup(p));p.distance=-1;CHECK(!w.pickup(p));
    p.distance=1;p.item.scene=9;CHECK(!w.pickup(p));p.item=x;CHECK(w.pickup(p));
}
void test_nearest_deterministic_and_ambiguous(){
    auto w=world();auto items=all_drop(w,actor(),1);
    PickupObservations obs{};obs[0]=observation(items[1]);obs[1]=observation(items[0]);obs[2]=observation(items[2],1,2);
    CHECK(w.nearest(obs)->item==items[0]);std::swap(obs[0],obs[1]);CHECK(w.nearest(obs)->item==items[0]);
    obs[3]=obs[0];obs[3].visible=false;CHECK(w.nearest(obs)->item==items[1]);
    CHECK(w.pickup_nearest(obs)&&w.pouch_count()==1&&w.item(items[0])->location==Location::ground);
}
void test_retirement_and_spawn_no_duplicate_ids(){
    auto w=world();const auto a=w.on_reaction(event(actor(),1,ReactionStyle::kick_soft)).items[0];
    CHECK(w.retire_actor(actor())&&!w.retire_actor(actor()));
    CHECK(count(w,Location::retired)==2&&count(w,Location::ground)==1);
    CHECK(!w.register_actor(actor())&&!w.on_reaction(event(actor(),2,ReactionStyle::kick_comic_recoil)).applied);
    CHECK(w.register_actor(actor(3,2))&&count(w,Location::npc)==3);
    CHECK(w.pickup(observation(a))&&w.pouch_count()==1);
    auto b=w.on_reaction(event(actor(3,2),1,ReactionStyle::kick_soft));CHECK(b.count==1&&b.items[0].id!=a.id);
}
void test_explicit_scene_reset_invalidates_everything(){
    auto w=world();auto a=all_drop(w,actor(),1)[0];CHECK(w.pickup(observation(a)));
    const auto old=latest(w,a.id);CHECK(!w.reset_scene(10)&&!w.reset_scene(9));
    CHECK(w.reset_scene(11)&&w.frame()==0&&w.pouch_count()==0&&!w.item(old));
    CHECK(w.begin_frame(1)&&w.register_actor(actor(3,1,11)));
    auto next=all_drop(w,actor(3,1,11),1)[0];CHECK(next.scene!=a.scene);
    CHECK(!w.pickup(observation(a))&&!w.equip(old,1)&&w.pickup(observation(next)));
}
void test_registration_capacity_is_atomic(){
    auto w=world();for(NpcId id=4;id<=10;++id)CHECK(w.register_actor(actor(id)));
    CHECK(!w.register_actor(actor(11))&&count(w,Location::npc)==24);
    for(NpcId id=3;id<=10;++id){CHECK(w.retire_actor(actor(id)));CHECK(w.register_actor(actor(id,2)));}
    CHECK(count(w,Location::retired)==24&&count(w,Location::npc)==24);
    CHECK(w.retire_actor(actor(3,2)));CHECK(!w.register_actor(actor(3,3)));
    CHECK(count(w,Location::retired)==27&&count(w,Location::npc)==21);
}
static UseContext on_foot_use(){
    UseContext p;p.active=p.connected=p.window_focused=p.on_foot=p.free=true;p.pickup_available=true;return p;
}
void test_pickup_edge_hold_cancel_and_vehicle_priority(){
    ContextUseEdge edge;auto p=on_foot_use();
    p.x_held=true;CHECK(edge.step(p)==UseTarget::none);p.x_held=false;CHECK(edge.step(p)==UseTarget::none);
    p.x_held=true;CHECK(edge.step(p)==UseTarget::pickup&&edge.step(p)==UseTarget::none);
    for(unsigned why=0;why<6;++why){
        auto good=on_foot_use();CHECK(edge.step(good)==UseTarget::none);
        auto blocked=good;blocked.x_held=true;
        if(why==0)blocked.active=false;
        if(why==1)blocked.connected=false;
        if(why==2)blocked.window_focused=false;
        if(why==3)blocked.on_foot=false;
        if(why==4)blocked.free=false;
        if(why==5)blocked.vehicle_requested=true;
        CHECK(edge.step(blocked)==UseTarget::none);good.x_held=true;CHECK(edge.step(good)==UseTarget::none);
        good.x_held=false;CHECK(edge.step(good)==UseTarget::none);good.x_held=true;CHECK(edge.step(good)==UseTarget::pickup);
    }
    edge.cancel();CHECK(edge.step(p)==UseTarget::none);
}
void test_y_existing_vehicle_action_unchanged(){
    PadRouter pad;PadSample sample;sample.connected=true;
    (void)pad.step(sample,true,false,true);sample.y=true;
    auto vehicle=pad.step(sample,true,false,true);CHECK(vehicle.actions.movement.interact_pressed);
    ContextUseEdge edge;auto p=on_foot_use();(void)edge.step(p);
    p.x_held=true;p.vehicle_requested=vehicle.actions.movement.interact_pressed;CHECK(edge.step(p)==UseTarget::none);
}
void test_shared_use_single_target_and_ambiguity(){
    ContextUseEdge edge;auto p=on_foot_use();
    p.pickup_available=false;p.vending_purchase_available=true;(void)edge.step(p);
    p.x_held=true;CHECK(edge.step(p)==UseTarget::vending_purchase);
    p.pickup_available=true;p.selected=UseTarget::pickup;CHECK(edge.step(p)==UseTarget::none);
    p.x_held=false;p.selected=UseTarget::none;(void)edge.step(p);p.x_held=true;
    CHECK(edge.step(p)==UseTarget::none);p.selected=UseTarget::vending_purchase;CHECK(edge.step(p)==UseTarget::none);
    p.x_held=false;(void)edge.step(p);p.x_held=true;CHECK(edge.step(p)==UseTarget::vending_purchase);
    p.x_held=false;p.selected=UseTarget::pickup;(void)edge.step(p);p.x_held=true;CHECK(edge.step(p)==UseTarget::pickup);
    p.x_held=false;p.pickup_available=false;(void)edge.step(p);p.x_held=true;CHECK(edge.step(p)==UseTarget::none);
    p.selected=UseTarget::vending_purchase;CHECK(edge.step(p)==UseTarget::none);
    p.x_held=false;p.selected=UseTarget::none;p.vending_purchase_available=false;p.red_roo_drink_available=true;(void)edge.step(p);
    p.x_held=true;CHECK(edge.step(p)==UseTarget::red_roo_drink);
    p.x_held=false;p.pickup_available=true;p.vending_purchase_available=true;(void)edge.step(p);p.x_held=true;
    CHECK(edge.step(p)==UseTarget::none);
    p.x_held=false;p.selected=UseTarget::red_roo_drink;(void)edge.step(p);p.x_held=true;CHECK(edge.step(p)==UseTarget::red_roo_drink);
}
void test_frame_guard_and_unavailable_inventory_actions(){
    auto w=world();auto a=all_drop(w,actor(),1)[0];CHECK(w.pickup(observation(a)));
    const auto in_pouch=latest(w,a.id);CHECK(w.begin_frame(2));CHECK(!w.equip(in_pouch,1)&&!w.drop(in_pouch,1,true));
    CHECK(w.equip(in_pouch,2));const auto equipped=*w.equipped(Slot::head);
    CHECK(!w.unequip(equipped,1)&&!w.drop(equipped,0,true));
    CHECK(w.unequip(equipped,2)&&w.drop(latest(w,a.id),2,true));
}
int main(){
    const std::array tests={test_light_and_soft_flair,test_stronger_drops_two_not_shirt,test_no_duplicate_reaction_or_item,
        test_rejected_and_fabricated_style_no_drop,test_existing_reaction_acceptance_contract,test_actual_contextual_kick_receipt,test_recovery_disarms_costume_and_no_replenish,
        test_stale_frame_cue_and_actor,test_shirt_cue_skipped_missing_and_expiry,test_pickup_equipment_full_outfit,test_swap_keep_and_unequip,test_pouch_limit_and_atomic_swap,
        test_drop_repickup_requires_fresh_revision,test_pickup_rejects_invalid_observations,test_nearest_deterministic_and_ambiguous,
        test_retirement_and_spawn_no_duplicate_ids,test_explicit_scene_reset_invalidates_everything,test_registration_capacity_is_atomic,
        test_pickup_edge_hold_cancel_and_vehicle_priority,test_y_existing_vehicle_action_unchanged,test_shared_use_single_target_and_ambiguity,test_frame_guard_and_unavailable_inventory_actions};
    unsigned n=0;for(auto t:tests){try{t();++n;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
    std::cout<<n<<" wardrobe acquisition cases passed (synthetic accepted reactions, cues and pickup observations)\n";
}
