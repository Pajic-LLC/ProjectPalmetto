#include "palmetto/red_roo.hpp"
#include "palmetto/context_controls.hpp"

#include <cassert>
#include <limits>
#include <cmath>

using namespace palmetto;
using namespace palmetto::red_roo;
namespace {
Context free_context(Grant grant=Grant::none) {
    Context c;
    c.character={.available=true,.support=Support::walkable};
    c.owner=ControlOwner::character;
    c.input_active=c.focused=c.free_on_foot=true;
    c.grant=grant;
    c.offer={.id=17,.unique_authored_red_roo=true,.same_active_region=true,.visible=true,.distance_metres=1};
    return c;
}
bool same(const Snapshot& a,const Snapshot& b) {
    return a.scene==b.scene&&a.cash_cents==b.cash_cents&&a.has_can==b.has_can&&a.remaining_ticks==b.remaining_ticks;
}
bool close(float a,float b) {return std::abs(a-b)<.0001F;}
void started(Session &s,SceneGeneration scene=1) {
    assert(s.begin_scene(scene));
    auto bought=s.step(scene,1,free_context(Grant::purchase));
    assert(bought.outcome==Outcome::purchased&&bought.vendor==17&&bought.paid_cents==price_cents&&bought.x_consumed);
    assert(s.step(scene,2,free_context(Grant::drink)).outcome==Outcome::drank);
    assert(s.snapshot().remaining_ticks==duration_ticks);
}
}
int main() {
    Session state;
    assert(state.step(1,1,free_context(Grant::purchase)).outcome==Outcome::ignored_tick);
    assert(state.snapshot().cash_cents==starting_cash_cents);
    assert(!state.begin_scene(0)&&state.begin_scene(10)&&!state.begin_scene(10));
    const auto initial=state.snapshot();
    // Only an actual arbiter grant spends. A nearby vendor alone is not a purchase.
    assert(state.step(10,1,free_context()).outcome==Outcome::none&&same(initial,state.snapshot()));
    auto bad=free_context(Grant::purchase);bad.character.attached=true;
    assert(state.step(10,2,bad).outcome==Outcome::context_unavailable&&same(initial,state.snapshot()));
    bad=free_context(Grant::purchase);bad.character.support=Support::airborne;
    assert(state.step(10,3,bad).outcome==Outcome::context_unavailable&&same(initial,state.snapshot()));
    bad=free_context(Grant::purchase);bad.mount_requested=true;
    assert(state.step(10,4,bad).x_consumed&&same(initial,state.snapshot()));
    bad=free_context(Grant::purchase);bad.free_on_foot=false;
    assert(state.step(10,5,bad).outcome==Outcome::context_unavailable&&same(initial,state.snapshot()));
    bad=free_context(Grant::purchase);bad.device_lost=true;
    assert(state.step(10,6,bad).outcome==Outcome::context_unavailable&&same(initial,state.snapshot()));
    bad=free_context(Grant::purchase);bad.focused=false;
    assert(state.step(10,7,bad).outcome==Outcome::context_unavailable&&same(initial,state.snapshot()));
    bad=free_context(Grant::purchase);bad.character.measured_velocity={2,0};
    assert(state.step(10,8,bad).outcome==Outcome::context_unavailable&&same(initial,state.snapshot()));
    bad=free_context(Grant::purchase);bad.character.pending_jump_speed=1;
    assert(state.step(10,9,bad).outcome==Outcome::context_unavailable&&same(initial,state.snapshot()));
    // Unknown, conflicting, off-region, hidden or nonfinite vendor offers
    // cannot authorize a transaction, even with a routed purchase gesture.
    for(unsigned n=0;n<6;++n){
        bad=free_context(Grant::purchase);
        switch(n){
            case 0:bad.offer.id=0;break;
            case 1:bad.offer.unique_authored_red_roo=false;break;
            case 2:bad.offer.same_active_region=false;break;
            case 3:bad.offer.visible=false;break;
            case 4:bad.offer.distance_metres=vending_reach+.01F;break;
            default:bad.offer.distance_metres=std::numeric_limits<float>::quiet_NaN();break;
        }
        assert(state.step(10,10+n,bad).outcome==Outcome::unavailable_vendor&&same(initial,state.snapshot()));
    }
    assert(state.step(10,16,free_context(Grant::drink)).outcome==Outcome::no_drink);
    auto buy=state.step(10,17,free_context(Grant::purchase));
    assert(buy.outcome==Outcome::purchased&&buy.vendor==17&&buy.paid_cents==300);
    assert(state.snapshot().has_can&&state.snapshot().cash_cents==900);
    const auto bought=state.snapshot();
    assert(state.step(10,17,free_context(Grant::purchase)).outcome==Outcome::ignored_tick&&same(bought,state.snapshot()));
    assert(state.step(10,18,free_context(Grant::purchase)).outcome==Outcome::slot_full&&same(bought,state.snapshot()));
    assert(state.step(10,19,free_context(Grant::drink)).outcome==Outcome::drank);
    assert(state.snapshot().active()&&!state.snapshot().has_can&&state.snapshot().seconds_left()==15);
    assert(close(state.speed_multiplier(),1.2F)&&close(state.hop_launch_multiplier(),1.12F));
    // Buy one reserve can during boost; drinking it early neither extends nor
    // wastes inventory. Reordered ordinals do not advance time or debit money.
    assert(state.step(10,20,free_context(Grant::purchase)).outcome==Outcome::purchased);
    assert(state.step(10,21,free_context(Grant::drink)).outcome==Outcome::boost_active);
    auto reserve=state.snapshot();
    assert(reserve.has_can&&reserve.cash_cents==600&&reserve.remaining_ticks==1798);
    assert(state.step(10,20,free_context(Grant::drink)).outcome==Outcome::ignored_tick&&same(reserve,state.snapshot()));
    assert(state.step(11,22,free_context(Grant::drink)).outcome==Outcome::ignored_tick&&same(reserve,state.snapshot()));

    // Replay real existing locomotion and cartoon event contracts under full,
    // taper and expired boost. No new hop, target, ownership or world force.
    Parameters p;
    CharacterObservation observed{.available=true,.support=Support::walkable};
    Locomotion locomotion(p);
    InputFrame input;input.hop_pressed=true;input.move={1,0};input.sprint=true;
    auto base=locomotion.step(input,observed);
    auto boosted=state.movement(base,p,observed,true);
    assert(boosted&&boosted->owner==base.owner&&boosted->anchor==base.anchor&&boosted->cue==base.cue);
    assert(close(boosted->jump_speed,base.jump_speed*1.12F)&&base.jump_speed>0);
    assert(close(boosted->desired.x,base.desired.x*1.2F)&&boosted->gait_weight==base.gait_weight);
    auto still=base;still.jump_speed=0;still.desired={};
    assert(state.movement(still,p,observed,true)->jump_speed==0);
    auto braced=base;braced.tail_braced=true;assert(state.movement(braced,p,observed,true)->jump_speed==braced.jump_speed);
    auto mount=base;mount.mount=MountIntent::enter;assert(state.movement(mount,p,observed,true)->desired==mount.desired);
    auto car=base;car.owner=ControlOwner::vehicle;assert(state.movement(car,p,observed,true)->desired==car.desired);
    assert(state.movement(base,p,observed,false)->desired==base.desired);
    auto invalid=base;invalid.jump_speed=std::numeric_limits<float>::infinity();assert(!state.movement(invalid,p,observed,true));
    auto highest=p;highest.sprint_speed=20;highest.sprint_hop_speed=12;
    auto near_cap=base;near_cap.desired={20,0};near_cap.jump_speed=12;
    auto capped=state.movement(near_cap,highest,observed,true);
    assert(capped&&magnitude(capped->desired)<=20&&capped->jump_speed<=12);
    // Use real current contextual strike emission, not invented kick combos.
    for(float charge:{.2F,.8F}){
        CartoonStrikes strikes;
        NpcOverlaps overlaps{};overlaps[0]={41,true,true};
        (void)strikes.step(true,41,false,charge,overlaps);
        std::optional<ReactionEvent> emitted;
        for(unsigned i=0;i<32&&!emitted;++i)emitted=strikes.step(true,41,false,{},overlaps).reaction;
        assert(emitted&&emitted->combo==0&&emitted->style==(charge<.4F?ReactionStyle::kick_soft:ReactionStyle::kick_comic_recoil));
        const auto adjusted=state.comic_reaction(*emitted);
        assert(adjusted&&adjusted->combo==0&&close(adjusted->strength,std::min(1.F,charge*1.2F)));
        NpcReaction actual(41);assert(actual.apply(*adjusted));
    }
    auto legacy=ReactionEvent{.sequence=1,.target=41,.style=ReactionStyle::kick_soft,.strength=.25F,.combo=1};
    assert(state.comic_reaction(legacy)); // legacy neutral ArcadeKick only
    legacy.combo=2;assert(!state.comic_reaction(legacy));
    ReactionEvent e{.sequence=1,.target=41,.style=ReactionStyle::kick_comic_recoil,.strength=.8F,.combo=0};
    auto reaction=state.comic_reaction(e);
    assert(reaction&&reaction->sequence==e.sequence&&reaction->target==e.target&&reaction->style==e.style&&reaction->combo==e.combo&&close(reaction->strength,.96F));
    NpcReaction npc(e.target);assert(npc.apply(*reaction)); // game reaction consumer, not engine force
    assert(!state.score_accepted_reaction(11,e,true,80));
    assert(!state.score_accepted_reaction(10,e,false,80));
    assert(state.score_accepted_reaction(10,e,true,80)==100);
    assert(!state.score_accepted_reaction(10,e,true,80));
    e.sequence=2;e.strength=1;assert(state.comic_reaction(e)->strength==1);
    e.strength=std::numeric_limits<float>::quiet_NaN();assert(!state.comic_reaction(e)&&!state.score_accepted_reaction(10,e,true,80));
    e.strength=.5F;
    const auto taper_at=19+duration_ticks-taper_ticks/2;
    assert(state.step(10,taper_at,free_context()).outcome==Outcome::none);
    assert(state.snapshot().remaining_ticks==taper_ticks/2&&close(state.speed_multiplier(),1.1F)&&close(state.hop_launch_multiplier(),1.06F));
    assert(close(state.comic_reaction(e)->strength,.55F)&&state.score_accepted_reaction(10,e,true,80)==90);
    assert(state.step(10,19+duration_ticks-1,free_context()).outcome==Outcome::none&&state.snapshot().active());
    assert(state.snapshot().seconds_left()==1);
    assert(state.step(10,19+duration_ticks,free_context()).outcome==Outcome::none&&!state.snapshot().active());
    assert(state.speed_multiplier()==1&&state.movement(base,p,observed,true)->desired==base.desired);
    e.sequence=3;assert(state.score_accepted_reaction(10,e,true,80)==80);
    assert(state.comic_reaction(e)->strength==e.strength);
    assert(state.step(10,20+duration_ticks,free_context(Grant::drink)).outcome==Outcome::drank&&!state.snapshot().has_can);
    assert(state.snapshot().remaining_ticks==duration_ticks);

    // Four actual purchases exhaust a fictional starting wallet. Insufficient
    // cash leaves wallet, inventory and vendor receipt intact; no free can.
    Session poor;assert(poor.begin_scene(1));
    UpdateOrdinal t=1;
    for(unsigned k=0;k<4;++k){
        assert(poor.step(1,t,free_context(Grant::purchase)).outcome==Outcome::purchased);
        assert(poor.step(1,t+1,free_context(Grant::drink)).outcome==Outcome::drank);
        t+=duration_ticks+2;
    }
    assert(poor.step(1,t,free_context(Grant::purchase)).outcome==Outcome::insufficient_cash);
    assert(poor.snapshot().cash_cents==0&&!poor.snapshot().has_can&&!poor.snapshot().active());
    assert(poor.credit_virtual_award(1,1,price_cents)&&!poor.credit_virtual_award(1,1,price_cents));
    assert(!poor.credit_virtual_award(2,2,price_cents));
    assert(!poor.credit_virtual_award(1,2,cash_cap_cents));
    assert(poor.snapshot().cash_cents==price_cents);
    assert(poor.step(1,t+1,free_context(Grant::purchase)).outcome==Outcome::purchased);
    assert(poor.begin_scene(2)&&poor.snapshot().cash_cents==0&&poor.snapshot().has_can&&!poor.snapshot().active());
    assert(!poor.begin_scene(1)&&!poor.credit_virtual_award(2,1,price_cents));
    assert(poor.step(1,t+2,free_context(Grant::drink)).outcome==Outcome::ignored_tick&&poor.snapshot().has_can);
    assert(poor.step(2,1,free_context(Grant::drink)).outcome==Outcome::drank);
    assert(poor.begin_scene(3)&&!poor.snapshot().active()&&!poor.snapshot().has_can&&poor.snapshot().cash_cents==0);
    const auto old_session=poor.snapshot();
    assert(!poor.reset_new_session(3)&&!poor.reset_new_session(1)&&same(old_session,poor.snapshot()));
    assert(poor.reset_new_session(4)&&poor.snapshot().cash_cents==starting_cash_cents&&!poor.snapshot().has_can);
    assert(poor.step(3,999,free_context(Grant::purchase)).outcome==Outcome::ignored_tick);
    assert(!poor.credit_virtual_award(3,999,price_cents)&&!poor.score_accepted_reaction(3,e,true,100));
    assert(poor.snapshot().cash_cents==starting_cash_cents&&!poor.snapshot().has_can);

    // Fixed tick equivalence: batched authoritative elapsed ordinals produce
    // exactly the same time/effects as per-tick gameplay, with no extra action.
    Session serial,gap;started(serial);started(gap);
    for(UpdateOrdinal ord=3;ord<=2+duration_ticks;++ord)(void)serial.step(1,ord,free_context());
    (void)gap.step(1,2+duration_ticks,free_context());
    assert(same(serial.snapshot(),gap.snapshot())&&!gap.snapshot().active());
    Session high;started(high);
    e.sequence=99;assert(high.score_accepted_reaction(1,e,true,std::numeric_limits<std::uint32_t>::max())==std::numeric_limits<std::uint32_t>::max());
    const auto before=high.snapshot();assert(!high.reset_new_session(0)&&same(before,high.snapshot()));
}
