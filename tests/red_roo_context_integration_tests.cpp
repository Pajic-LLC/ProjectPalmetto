#include "palmetto/red_roo.hpp"
#include "palmetto/context_use.hpp"
#include "palmetto/wardrobe.hpp"
#include <cassert>
using namespace palmetto;
using namespace palmetto::red_roo;

int main(){
    Session roo;assert(roo.begin_scene(10));
    wardrobe::Wardrobe clothing(10);
    assert(clothing.begin_frame(1));
    const wardrobe::ActorRef actor{10,3,1};
    assert(clothing.register_actor(actor));
    NpcReaction npc(actor.id);
    const ReactionEvent event{1,actor.id,ReactionStyle::punch_stagger,.25F,1};
    assert(npc.apply(event));
    const auto drop=clothing.on_reaction({1,actor,event,npc.phase(),true});
    assert(drop.applied&&drop.count==1);
    ContextUseEdge arbiter;
    UseContext input;
    input.active=input.connected=input.window_focused=input.on_foot=input.free=true;
    input.pickup_available=input.vending_purchase_available=true;
    std::uint64_t tick=1;
    Context use;
    use.character={.available=true,.support=Support::walkable};
    use.owner=ControlOwner::character;
    use.input_active=use.focused=use.free_on_foot=true;
    use.offer={.id=17,.unique_authored_red_roo=true,.same_active_region=true,.visible=true,.distance_metres=1};
    auto dispatch=[&](bool buy_available=true){
        ++tick;assert(clothing.begin_frame(tick));
        const auto action=arbiter.step(input);
        use.grant=Grant::none;
        if(action==UseTarget::pickup)
            assert(clothing.pickup({tick,drop.items[0],true,true,.4F}));
        else if(action==UseTarget::vending_purchase)
            use.grant=Grant::purchase;
        else if(action==UseTarget::red_roo_drink)
            use.grant=Grant::drink;
        use.offer.visible=buy_available;
        const auto receipt=roo.step(10,tick,use);
        return receipt;
    };
    // Ambiguous targets consume the raw press with no subsystem dispatch.
    (void)dispatch();input.x_held=true;
    assert(dispatch().outcome==Outcome::none&&roo.snapshot().cash_cents==starting_cash_cents&&clothing.pouch_count()==0);
    input.selected=UseTarget::vending_purchase;
    assert(dispatch().outcome==Outcome::none); // still held, no retarget
    input.x_held=false;(void)dispatch();input.x_held=true;
    assert(dispatch().outcome==Outcome::purchased&&roo.snapshot().has_can&&clothing.pouch_count()==0);
    input.vending_purchase_available=false;input.red_roo_drink_available=true;
    input.selected=UseTarget::pickup;
    assert(dispatch().outcome==Outcome::none&&clothing.pouch_count()==0);
    input.x_held=false;(void)dispatch();input.x_held=true;
    assert(dispatch().outcome==Outcome::none&&clothing.pouch_count()==1&&roo.snapshot().has_can);
    input.pickup_available=false;input.selected=UseTarget::red_roo_drink;
    input.x_held=false;(void)dispatch();input.x_held=true;
    assert(dispatch().outcome==Outcome::drank&&clothing.pouch_count()==1&&!roo.snapshot().has_can);
    // A stale explicit target never falls through to a newly available vendor.
    input.red_roo_drink_available=false;input.vending_purchase_available=true;
    input.selected=UseTarget::pickup;input.x_held=false;(void)dispatch();input.x_held=true;
    assert(dispatch().outcome==Outcome::none&&roo.snapshot().cash_cents==starting_cash_cents-price_cents);
    // Existing Y wins. Holding X through a Y or focus/device cancellation does
    // not manufacture a new X grant.
    input.selected=UseTarget::vending_purchase;input.x_held=false;(void)dispatch();
    input.vehicle_requested=true;input.x_held=true;
    assert(dispatch().outcome==Outcome::none);input.vehicle_requested=false;
    assert(dispatch().outcome==Outcome::none);
    input.x_held=false;(void)dispatch();input.x_held=true;input.connected=false;
    assert(dispatch().outcome==Outcome::none);input.connected=true;
    assert(dispatch().outcome==Outcome::none);
    input.x_held=false;(void)dispatch();input.x_held=true;
    // Selected machine vanished from authoritative observation after routing:
    // the failed edge stays consumed, no money/garment mutation or fallback.
    const auto denied=dispatch(false);
    assert(denied.outcome==Outcome::unavailable_vendor&&denied.x_consumed&&clothing.pouch_count()==1);
    assert(dispatch().outcome==Outcome::none&&!roo.snapshot().has_can);
    input.x_held=false;(void)dispatch();input.x_held=true;
    assert(dispatch().outcome==Outcome::purchased&&roo.snapshot().has_can&&clothing.pouch_count()==1);
    assert(roo.snapshot().cash_cents==starting_cash_cents-2*price_cents&&roo.snapshot().active());
}
