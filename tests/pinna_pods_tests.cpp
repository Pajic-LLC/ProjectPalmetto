#include "palmetto/pinna_pods.hpp"
#include <cassert>
#include <limits>
using namespace palmetto;
using namespace palmetto::pinna;
namespace {
WornObservation worn(FrameId frame=1,SceneGeneration scene=1,PairId pair=77,NpcId npc=3,std::uint64_t spawn=9){
    return {.frame=frame,.wearer={scene,npc,spawn},.pair=pair,.bindings={11,12,true},.observed_both_worn=true};
}
wardrobe::AcceptedReaction accepted(const WornObservation& o,FrameId frame=1,std::uint64_t sequence=1){
    ReactionEvent event{sequence,o.wearer.id,ReactionStyle::kick_comic_recoil,.75F,0};
    NpcReaction npc(o.wearer.id);
    const bool ok=npc.apply(event);
    return {frame,o.wearer,event,npc.phase(),ok};
}
PickupObservation pickup(FrameId frame,PairRef pair){
    return {frame,pair,true,true,true,true,true,.3F};
}
}
int main(){
    Inventory i;
    assert(!i.register_worn(worn())&&!i.begin_frame(1));
    assert(i.begin_scene(1)&&i.begin_frame(1));
    auto o=worn();auto bad=o;
    bad.bindings.right=0;assert(!i.register_worn(bad));
    bad=o;bad.bindings.right=bad.bindings.left;assert(!i.register_worn(bad));
    bad=o;bad.bindings.reviewed_same_actor=false;assert(!i.register_worn(bad));
    bad=o;bad.observed_both_worn=false;assert(!i.register_worn(bad));
    bad=o;bad.wearer.scene=2;assert(!i.register_worn(bad));
    const auto pair=i.register_worn(o);
    assert(pair&&pair->revision==1&&!i.owns_pair()&&!i.register_worn(o));
    bad=o;bad.pair=78;assert(!i.register_worn(bad)); // one pair per actual wearer
    bad=o;bad.wearer.spawn=10;assert(!i.register_worn(bad)); // unique pair identity
    bad.pair=78;assert(!i.register_worn(bad)); // same NPC slot across a new spawn must not duplicate a live pair
    auto receipt=accepted(o);assert(receipt.accepted);
    // The same accepted fictional event can produce separate explicit
    // garment and pair observations without sharing an item identity.
    wardrobe::Wardrobe garments(1);
    assert(garments.begin_frame(1)&&garments.register_actor(o.wearer));
    const auto garment_drop=garments.on_reaction(receipt);
    assert(garment_drop.applied&&garment_drop.count>0);
    auto invalid=receipt;invalid.accepted=false;assert(!i.authorize_drop(*pair,invalid));
    invalid=receipt;invalid.actor.spawn=42;assert(!i.authorize_drop(*pair,invalid));
    invalid=receipt;invalid.event.combo=1;assert(!i.authorize_drop(*pair,invalid));
    invalid=receipt;invalid.phase=NpcReactionPhase::normal;assert(!i.authorize_drop(*pair,invalid));
    DropObservation drop{1,*pair,o.wearer,receipt.event.sequence,true,true};
    assert(!i.observe_drop(drop)); // no accepted token yet
    assert(i.authorize_drop(*pair,receipt)&&!i.authorize_drop(*pair,receipt));
    drop.observed_both_removed=false;assert(!i.observe_drop(drop));
    drop.observed_both_removed=true;drop.observed_same_pair_on_ground=false;assert(!i.observe_drop(drop));
    assert(i.begin_frame(2)&&garments.begin_frame(2)&&!i.observe_drop(drop)); // stale observation
    drop.frame=2;drop.observed_same_pair_on_ground=true;drop.accepted_sequence=2;assert(!i.observe_drop(drop));
    drop.accepted_sequence=1;
    const auto ground=i.observe_drop(drop);
    assert(ground&&ground->revision==2&&!i.observe_drop(drop));
    auto p=pickup(2,*ground);
    assert(!i.pickup(UseTarget::vending_purchase,*ground,p));
    assert(!i.pickup(UseTarget::pickup,{},p)); // another item domain or no selected pair
    assert(!i.pickup(UseTarget::pickup,*pair,p)); // stale selected revision
    p.current_exact_proxy=false;assert(!i.pickup(UseTarget::pickup,*ground,p));
    p=pickup(2,*ground);p.same_active_region=false;assert(!i.pickup(UseTarget::pickup,*ground,p));
    p=pickup(2,*ground);p.visible=false;assert(!i.pickup(UseTarget::pickup,*ground,p));
    p=pickup(2,*ground);p.in_reach=false;assert(!i.pickup(UseTarget::pickup,*ground,p));
    p=pickup(2,*ground);p.interaction_still_free_on_foot=false;assert(!i.pickup(UseTarget::pickup,*ground,p));
    p=pickup(2,*ground);p.distance=std::numeric_limits<float>::quiet_NaN();assert(!i.pickup(UseTarget::pickup,*ground,p));
    p=pickup(2,*ground);
    // Actual common contextual edge; explicit item-specific route resolves
    // garment versus Pinna before either subsystem is invoked.
    ContextUseEdge arbiter;
    UseContext use;
    use.active=use.connected=use.window_focused=use.on_foot=use.free=use.pickup_available=true;
    assert(arbiter.step(use)==UseTarget::none);
    use.x_held=true;auto grant=arbiter.step(use);
    assert(grant==UseTarget::pickup);
    // One explicit garment selection; forwarding the same grant without an
    // exact selected pair cannot take the buds as well.
    assert(garments.pickup({2,garment_drop.items[0],true,true,.3F}));
    assert(!i.pickup(grant,{},p)&&!i.owns_pair()&&garments.pouch_count()==1);
    assert(arbiter.step(use)==UseTarget::none);
    use.x_held=false;assert(arbiter.step(use)==UseTarget::none);
    use.x_held=true;grant=arbiter.step(use);
    // Now a distinct selected pair; no second wardrobe pickup call.
    assert(grant==UseTarget::pickup&&i.pickup(grant,*ground,p)&&i.owns_pair()&&i.owned_pair()==77&&garments.pouch_count()==1);
    assert(arbiter.step(use)==UseTarget::none&&!i.pickup(grant,*ground,p));
    // A second pair can drop in the world, but never replace/duplicate owned pair.
    auto second=worn(2,1,78,4,1);
    auto second_pair=i.register_worn(second);
    const auto second_receipt=accepted(second,2);
    assert(second_pair&&i.authorize_drop(*second_pair,second_receipt));
    auto second_ground=i.observe_drop({2,*second_pair,second.wearer,1,true,true});
    assert(second_ground&&!i.pickup(UseTarget::pickup,*second_ground,pickup(2,*second_ground)));
    assert(i.owned_pair()==77);
    assert(i.begin_scene(2)&&i.owned_pair()==77&&!i.begin_scene(1)&&i.begin_frame(1));
    assert(!i.register_worn(worn(1,2,77))&&!i.pickup(UseTarget::pickup,*ground,p));
    assert(!i.reset_new_session(2)&&i.reset_new_session(3)&&!i.owns_pair());
    // An accepted reaction may be followed by a short delayed authoritative
    // accessory presentation, but an old token can't authorize later drops.
    Inventory timed;assert(timed.begin_scene(1)&&timed.begin_frame(1));
    auto item=timed.register_worn(o);
    assert(item&&timed.authorize_drop(*item,receipt));
    assert(timed.begin_frame(122));
    assert(!timed.observe_drop({122,*item,o.wearer,1,true,true}));
    assert(!timed.authorize_drop(*item,receipt));
    auto next=accepted(o,122,2);assert(timed.authorize_drop(*item,next));
    assert(timed.observe_drop({122,*item,o.wearer,2,true,true}));
}
