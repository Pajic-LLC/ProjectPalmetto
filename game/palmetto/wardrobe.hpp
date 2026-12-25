#pragma once
#include "arcade_reactions.hpp"
#include "context_use.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>

namespace palmetto::wardrobe {
// Game-owned costume state only. No geometry, physical damage, injury model,
// asset import, animation, or runtime access. Apply only already accepted
// cartoon reactions and authoritative costume-pose/pickup observations.
using SceneId=std::uint64_t;
using FrameId=std::uint64_t;
using ItemId=std::uint64_t;
enum class Slot : std::uint8_t {head,eyes,torso};
enum class Kind : std::uint8_t {bucket_hat,sunglasses,hawaiian_shirt};
constexpr Slot slot_of(Kind kind) noexcept {
    switch(kind){
        case Kind::bucket_hat:return Slot::head;
        case Kind::sunglasses:return Slot::eyes;
        case Kind::hawaiian_shirt:return Slot::torso;
    }
    return Slot::head; // internal kinds are only created by register_actor
}
struct ActorRef {
    SceneId scene=0;
    NpcId id=0;
    std::uint64_t spawn=0;
    friend constexpr bool operator==(const ActorRef&,const ActorRef&)=default;
};
struct ItemRef {
    SceneId scene=0;
    ItemId id=0;
    std::uint64_t revision=0;
    friend constexpr bool operator==(const ItemRef&,const ItemRef&)=default;
};
enum class Location : std::uint8_t {empty,npc,ground,pouch,equipped,retired};
enum class DropSource : std::uint8_t {none,npc,player};
struct DropOrigin {
    DropSource source=DropSource::none;
    ActorRef actor{};
    FrameId frame=0;
};
struct ItemView {
    ItemRef ref{};
    Kind kind=Kind::bucket_hat;
    Location location=Location::empty;
    ActorRef wearer{};
    DropOrigin origin{};
};
struct WardrobeSet {bool hat=true,glasses=true,shirt=true;};
struct AcceptedReaction {
    FrameId frame=0;
    ActorRef actor{};
    ReactionEvent event{};
    NpcReactionPhase phase=NpcReactionPhase::normal;
    bool accepted=false;
};
struct CostumeCue {
    FrameId frame=0;
    ActorRef actor{};
    std::uint64_t reaction_sequence=0;
    NpcReactionPhase phase=NpcReactionPhase::normal;
    bool downed_pickup_pose=false; // reviewed, actually observed comedy cue
};
struct DropBatch {
    bool applied=false; // valid receipt/cue; may have no remaining garments
    std::array<ItemRef,2> items{};
    unsigned count=0;
};
struct PickupObservation {
    FrameId frame=0;
    ItemRef item{};
    bool visible=false,in_reach=false;
    float distance=0; // ordering only; in_reach is decided by actual host
};
using PickupObservations=std::array<PickupObservation,8>;

// Route X through one shared ContextUseEdge before selecting pickup.
// Wardrobe itself does not poll, own, or bind any device button.
class Wardrobe {
public:
    static constexpr unsigned actor_capacity=8;
    static constexpr unsigned item_capacity=48;
    static constexpr unsigned pouch_capacity=6;
    using ItemViews=std::array<ItemView,item_capacity>;
private:
    struct Actor {
        ActorRef ref{};
        bool live=false;
        std::uint64_t last_sequence=0;
        std::uint64_t shirt_cue=0;
        FrameId recoil_started=0,pose_observed=0;
    };
    std::array<Actor,actor_capacity> actors_{};
    ItemViews items_{};
    SceneId scene_;
    FrameId frame_=0;
    // NpcReaction has an 18 fixed-tick comic-recoil phase. This is a
    // conservative receipt lifetime, not a separate reaction simulation.
    static constexpr FrameId max_recoil_receipt_ticks=18;
    ItemId next_item_=1;
    Actor* find_actor(ActorRef ref) noexcept {
        if(ref.scene!=scene_||!ref.id||!ref.spawn)return nullptr;
        for(auto& a:actors_)if(a.live&&a.ref==ref)return &a;
        return nullptr;
    }
    const ItemView* find_item(ItemRef ref) const noexcept {
        if(!ref.id||!ref.revision||ref.scene!=scene_)return nullptr;
        for(const auto& x:items_)if(x.location!=Location::empty&&x.location!=Location::retired&&x.ref==ref)return &x;
        return nullptr;
    }
    ItemView* find_item(ItemRef ref) noexcept {
        if(const auto* value=static_cast<const Wardrobe&>(*this).find_item(ref))
            return &items_[static_cast<std::size_t>(value-items_.data())];
        return nullptr;
    }
    static bool can_transfer(const ItemView& x) noexcept {
        return x.ref.revision<std::numeric_limits<std::uint64_t>::max();
    }
    static void transfer(ItemView& x,Location where,DropOrigin origin={}) noexcept {
        ++x.ref.revision;
        x.location=where;x.wearer={};x.origin=origin;
    }
    ItemView* worn(ActorRef ref,Kind kind) noexcept {
        for(auto& x:items_)if(x.location==Location::npc&&x.wearer==ref&&x.kind==kind)return &x;
        return nullptr;
    }
    void fall(DropBatch& out,ActorRef actor,Kind kind) noexcept {
        if(auto* x=worn(actor,kind);x&&can_transfer(*x)){
            transfer(*x,Location::ground,{DropSource::npc,actor,frame_});
            out.items[out.count++]=x->ref; // callers request at most two
        }
    }
    [[nodiscard]] bool current(FrameId f) const noexcept {return f&&f==frame_;}
    [[nodiscard]] bool eligible(const PickupObservation& obs) const noexcept {
        const auto* x=find_item(obs.item);
        return current(obs.frame)&&obs.visible&&obs.in_reach&&std::isfinite(obs.distance)&&
               obs.distance>=0&&x&&x->location==Location::ground;
    }
    static bool valid_event(const ReactionEvent& event,NpcReactionPhase phase) noexcept {
        if(!event.target||!event.sequence||!std::isfinite(event.strength)||event.strength<0||event.strength>1)return false;
        // Style/phase corroboration, not a second reaction controller.
        // Contextual kicks have combo=0; legacy ArcadeKick emits combo=1.
        switch(event.style){
            case ReactionStyle::punch_stagger:return phase==NpcReactionPhase::stagger&&event.combo>=1&&event.combo<=3;
            case ReactionStyle::kick_soft:return phase==NpcReactionPhase::stagger&&event.combo<=1;
            case ReactionStyle::kick_comic_recoil:return phase==NpcReactionPhase::comic_recoil&&event.combo<=1;
        }
        return false;
    }
public:
    explicit Wardrobe(SceneId scene):scene_(scene) {
        if(!scene_)throw std::invalid_argument("null wardrobe scene");
    }
    [[nodiscard]] SceneId scene() const noexcept {return scene_;}
    [[nodiscard]] FrameId frame() const noexcept {return frame_;}
    // Caller supplies actual monotonically increasing fixed solver tick.
    bool begin_frame(FrameId frame) noexcept {
        if(!frame||frame<=frame_)return false;
        for(auto& a:actors_)if(a.shirt_cue){
            if(frame-frame_!=1||a.pose_observed!=frame_||
               frame-a.recoil_started>=max_recoil_receipt_ticks)a.shirt_cue=0;
        }
        frame_=frame;return true;
    }
    // Explicit new scene only: all old handles become invalid. This prototype
    // has no save/load or cross-scene persistence implementation.
    bool reset_scene(SceneId next) noexcept {
        if(next<=scene_)return false;
        actors_={};items_={};scene_=next;frame_=0;next_item_=1;
        return true;
    }
    // Input/scene evidence loss invalidates a pending costume cue, not clothing.
    void cancel_pending_costumes() noexcept {for(auto& actor:actors_)actor.shirt_cue=0;}
    [[nodiscard]] const ItemViews& items() const noexcept {return items_;}
    [[nodiscard]] std::optional<ItemView> item(ItemRef ref) const noexcept {
        if(const auto* x=find_item(ref))return *x;
        return std::nullopt;
    }
    [[nodiscard]] unsigned pouch_count() const noexcept {
        unsigned n=0;for(const auto& x:items_)if(x.location==Location::pouch)++n;
        return n;
    }
    [[nodiscard]] std::optional<ItemRef> equipped(Slot slot) const noexcept {
        for(const auto& x:items_)if(x.location==Location::equipped&&slot_of(x.kind)==slot)return x.ref;
        return std::nullopt;
    }
    // Stable NPC identity + increasing spawn instance for an explicitly retired
    // actor only. Recovery is never registration and never restores lost items.
    // Capacity refusal is atomic and does not create partial outfits.
    bool register_actor(ActorRef ref,WardrobeSet kit={}) noexcept {
        if(ref.scene!=scene_||!ref.id||!ref.spawn||!frame_)return false;
        Actor* row=nullptr;
        for(auto& a:actors_)if(a.ref.id==ref.id){
            if(a.live||ref.spawn<=a.ref.spawn)return false;
            row=&a;break;
        }
        if(!row)for(auto& a:actors_)if(!a.ref.id){row=&a;break;}
        const unsigned count=static_cast<unsigned>(kit.hat)+static_cast<unsigned>(kit.glasses)+static_cast<unsigned>(kit.shirt);
        unsigned free=0;for(const auto& item:items_)if(item.location==Location::empty)++free;
        if(!row||free<count||next_item_>std::numeric_limits<ItemId>::max()-count)return false;
        *row={ref,true,0,0,0,0};
        const std::array kinds={Kind::bucket_hat,Kind::sunglasses,Kind::hawaiian_shirt};
        const std::array enabled={kit.hat,kit.glasses,kit.shirt};
        for(std::size_t k=0;k<kinds.size();++k)if(enabled[k]){
            for(auto& item:items_)if(item.location==Location::empty){
                item={{scene_,next_item_++,1},kinds[k],Location::npc,ref,{}};
                break;
            }
        }
        return true;
    }
    bool retire_actor(ActorRef ref) noexcept {
        auto* a=find_actor(ref);
        if(!a)return false;
        for(auto& x:items_)if(x.location==Location::npc&&x.wearer==ref){
            // Retired records stay reserved for this scene; never reuse IDs.
            x.location=Location::retired;x.wearer={};x.origin={};
        }
        a->live=false;a->shirt_cue=0;
        return true;
    }
    // Light box: glasses; soft comic kick: hat; stronger comic recoil:
    // each remaining accessory once. No shirt until separate observed cue.
    [[nodiscard]] DropBatch on_reaction(const AcceptedReaction& receipt) noexcept {
        DropBatch out{};
        auto* a=find_actor(receipt.actor);
        if(!a||!receipt.accepted||!current(receipt.frame)||
           receipt.event.target!=receipt.actor.id||receipt.event.sequence<=a->last_sequence||
           !valid_event(receipt.event,receipt.phase))return out;
        a->last_sequence=receipt.event.sequence;
        a->shirt_cue=0;
        out.applied=true;
        switch(receipt.event.style){
            case ReactionStyle::punch_stagger:fall(out,receipt.actor,Kind::sunglasses);break;
            case ReactionStyle::kick_soft:fall(out,receipt.actor,Kind::bucket_hat);break;
            case ReactionStyle::kick_comic_recoil:
                fall(out,receipt.actor,Kind::bucket_hat);fall(out,receipt.actor,Kind::sunglasses);
                a->shirt_cue=receipt.event.sequence;a->recoil_started=a->pose_observed=frame_;break;
        }
        return out;
    }
    // A current authored downed costume-pickup pose is required beyond comic
    // recoil itself. Non-recoil observations disarm it; recovery never creates
    // clothing. The host must feed each live actor's actual current phase.
    [[nodiscard]] DropBatch observe_costume(const CostumeCue& cue) noexcept {
        DropBatch out{};
        auto* a=find_actor(cue.actor);
        if(!a||!current(cue.frame)||!cue.reaction_sequence||cue.reaction_sequence!=a->last_sequence)return out;
        switch(cue.phase){
            case NpcReactionPhase::normal:
            case NpcReactionPhase::stagger:
            case NpcReactionPhase::flee:
            case NpcReactionPhase::recover:
                a->shirt_cue=0;out.applied=true;return out;
            case NpcReactionPhase::comic_recoil:break;
            default:return out;
        }
        if(a->shirt_cue!=cue.reaction_sequence)return out;
        a->pose_observed=frame_;
        if(!cue.downed_pickup_pose)return out;
        a->shirt_cue=0;out.applied=true;
        fall(out,cue.actor,Kind::hawaiian_shirt);
        return out;
    }
    // Item revision binds observation to the actual current drop; a later
    // re-drop of the same serial invalidates old pickup observations.
    bool pickup(const PickupObservation& obs) noexcept {
        if(!eligible(obs)||pouch_count()>=pouch_capacity)return false;
        auto* x=find_item(obs.item);
        if(!x||!can_transfer(*x))return false;
        transfer(*x,Location::pouch);return true;
    }
    [[nodiscard]] std::optional<PickupObservation> nearest(const PickupObservations& all) const noexcept {
        std::optional<PickupObservation> best;
        for(const auto& p:all){
            if(!eligible(p))continue;
            // Never accept ambiguous duplicate observations of one serial.
            unsigned appearances=0;for(const auto& other:all)
                if(other.item.scene==p.item.scene&&other.item.id==p.item.id)++appearances;
            if(appearances!=1)continue;
            if(!best||p.distance<best->distance||(p.distance==best->distance&&p.item.id<best->item.id))best=p;
        }
        return best;
    }
    bool pickup_nearest(const PickupObservations& all) noexcept {
        const auto best=nearest(all);return best&&pickup(*best);
    }
    // Equip from pouch, returning old slot occupant to pouch atomically.
    // Full pouch is allowed here because one incoming slot is vacated.
    bool equip(ItemRef ref,FrameId frame) noexcept {
        if(!current(frame))return false;
        auto* x=find_item(ref);
        if(!x||x->location!=Location::pouch||!can_transfer(*x))return false;
        ItemView* old=nullptr;
        for(auto& y:items_)if(y.location==Location::equipped&&slot_of(y.kind)==slot_of(x->kind)){old=&y;break;}
        if(old&&!can_transfer(*old))return false;
        if(old)transfer(*old,Location::pouch);
        transfer(*x,Location::equipped);return true;
    }
    bool unequip(ItemRef ref,FrameId frame) noexcept {
        if(!current(frame)||pouch_count()>=pouch_capacity)return false;
        auto* x=find_item(ref);
        if(!x||x->location!=Location::equipped||!can_transfer(*x))return false;
        transfer(*x,Location::pouch);return true;
    }
    // Caller must supply an actual approved nearby pickup surface; this lane
    // only records origin, never invents transform/placement or launches it.
    bool drop(ItemRef ref,FrameId frame,bool surface_available) noexcept {
        if(!current(frame)||!surface_available)return false;
        auto* x=find_item(ref);
        if(!x||(x->location!=Location::equipped&&x->location!=Location::pouch)||!can_transfer(*x))return false;
        transfer(*x,Location::ground,{DropSource::player,{},frame_});return true;
    }
};
} // namespace palmetto::wardrobe
