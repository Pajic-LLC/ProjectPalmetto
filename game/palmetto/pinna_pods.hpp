#pragma once
#include "wardrobe.hpp"
#include "context_use.hpp"
#include <array>
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <limits>
#include <optional>

namespace palmetto::pinna {
// Original fictional accessory. One pair is one inventory item, with distinct
// left/right ear presentation slots. No device, recording, song or asset I/O.
using PairId=std::uint64_t;
using SceneGeneration=wardrobe::SceneId;
using FrameId=wardrobe::FrameId;
using ActorRef=wardrobe::ActorRef;
enum class EarSlot : std::uint8_t {left,right};
struct EarBindings {
    // Opaque authored rig binding handles; never derive from names or infer
    // skeletal geometry. Host attests they are current on the intended actor.
    std::uint64_t left=0,right=0;
    bool reviewed_same_actor=false;
    friend bool operator==(const EarBindings&,const EarBindings&)=default;
    [[nodiscard]] bool valid() const noexcept {return left&&right&&left!=right&&reviewed_same_actor;}
};
struct PairRef {
    SceneGeneration scene=0;PairId id=0;std::uint64_t revision=0;
    friend bool operator==(const PairRef&,const PairRef&)=default;
};
enum class Location : std::uint8_t {empty,npc_worn,ground,player_owned};
struct PairView {
    PairRef ref{};
    Location location=Location::empty;
    ActorRef original_wearer{};
    EarBindings original_slots{};
};
struct WornObservation {
    FrameId frame=0;
    ActorRef wearer{};
    PairId pair=0;
    EarBindings bindings{};
    bool observed_both_worn=false;
};
struct DropObservation {
    FrameId frame=0;
    PairRef pair{};
    ActorRef wearer{};
    std::uint64_t accepted_sequence=0;
    // Proof from the actual authored accessory presenter, not just a reaction
    // animation/body position. State does not create or move a world object.
    bool observed_same_pair_on_ground=false,observed_both_removed=false;
};
struct PickupObservation {
    FrameId frame=0;
    PairRef pair{};
    bool current_exact_proxy=false,same_active_region=false,visible=false,in_reach=false;
    bool interaction_still_free_on_foot=false;
    float distance=0;
};
class Inventory final {
    std::array<PairView,8> pairs_{};
    struct DropToken {std::uint64_t sequence=0;FrameId issued=0;};
    std::array<DropToken,8> drops_{};
    static constexpr FrameId drop_proof_window_ticks=120;
    SceneGeneration scene_=0;
    FrameId frame_=0;
    PairId owned_=0;
    [[nodiscard]] bool current(FrameId f) const noexcept {return scene_&&frame_&&f==frame_;}
    PairView* find(PairRef ref) noexcept {
        if(!ref.id||!ref.revision||ref.scene!=scene_)return nullptr;
        for(auto& pair:pairs_)if(pair.location!=Location::empty&&pair.ref==ref)return &pair;
        return nullptr;
    }
    static bool reaction_valid(const wardrobe::AcceptedReaction& receipt,const PairView& pair,FrameId frame) noexcept {
        const auto& e=receipt.event;
        if(!receipt.accepted||receipt.frame!=frame||receipt.actor!=pair.original_wearer||
            e.target!=receipt.actor.id||!e.sequence||!std::isfinite(e.strength)||e.strength<0||e.strength>1)return false;
        switch(e.style){
            case ReactionStyle::punch_stagger:return receipt.phase==NpcReactionPhase::stagger&&e.combo>=1&&e.combo<=3;
            case ReactionStyle::kick_soft:return receipt.phase==NpcReactionPhase::stagger&&e.combo<=1;
            case ReactionStyle::kick_comic_recoil:return receipt.phase==NpcReactionPhase::comic_recoil&&e.combo==0;
        }
        return false;
    }
public:
    [[nodiscard]] SceneGeneration scene() const noexcept {return scene_;}
    [[nodiscard]] PairId owned_pair() const noexcept {return owned_;}
    [[nodiscard]] bool owns_pair() const noexcept {return owned_!=0;}
    [[nodiscard]] const auto& pairs() const noexcept {return pairs_;}
    // Owned item persists across scene changes; NPC/ground observations and
    // revision handles do not. A fresh session reset is explicit/newer only.
    [[nodiscard]] bool begin_scene(SceneGeneration scene) noexcept {
        if(!scene||scene<=scene_)return false;
        scene_=scene;frame_=0;pairs_={};drops_={};return true;
    }
    [[nodiscard]] bool reset_new_session(SceneGeneration scene) noexcept {
        if(!scene||scene<=scene_)return false;
        *this=Inventory{};scene_=scene;return true;
    }
    [[nodiscard]] bool begin_frame(FrameId frame) noexcept {
        if(!scene_||!frame||frame<=frame_)return false;
        frame_=frame;return true;
    }
    [[nodiscard]] std::optional<PairRef> register_worn(const WornObservation& o) noexcept {
        if(!current(o.frame)||o.wearer.scene!=scene_||!o.wearer.id||!o.wearer.spawn||
            !o.pair||o.pair==owned_||!o.observed_both_worn||!o.bindings.valid())return std::nullopt;
        for(const auto& p:pairs_)if(p.location!=Location::empty&&(p.ref.id==o.pair||p.original_wearer.id==o.wearer.id))return std::nullopt;
        for(auto& p:pairs_)if(p.location==Location::empty){
            p={{scene_,o.pair,1},Location::npc_worn,o.wearer,o.bindings};return p.ref;
        }
        return std::nullopt;
    }
    // Accepted game reaction authorizes a bounded attempt only. It does
    // not spawn a prop or assert that both ear items actually came off.
    [[nodiscard]] bool authorize_drop(PairRef pair,const wardrobe::AcceptedReaction& receipt) noexcept {
        auto* p=find(pair);
        if(!p||p->location!=Location::npc_worn||!current(receipt.frame)||!reaction_valid(receipt,*p,frame_))return false;
        auto& token=drops_[static_cast<std::size_t>(p-pairs_.data())];
        if(receipt.event.sequence<=token.sequence)return false;
        token={receipt.event.sequence,frame_};return true;
    }
    [[nodiscard]] std::optional<PairRef> observe_drop(const DropObservation& o) noexcept {
        if(!current(o.frame)||!o.observed_same_pair_on_ground||!o.observed_both_removed)return std::nullopt;
        auto* p=find(o.pair);
        if(!p||p->location!=Location::npc_worn||p->ref.revision==std::numeric_limits<std::uint64_t>::max()||
            o.wearer!=p->original_wearer)return std::nullopt;
        const auto& token=drops_[static_cast<std::size_t>(p-pairs_.data())];
        if(!token.issued||!o.accepted_sequence||token.sequence!=o.accepted_sequence||
            frame_-token.issued>drop_proof_window_ticks)return std::nullopt;
        p->location=Location::ground;++p->ref.revision;return p->ref;
    }
    // UseTarget::pickup must additionally resolve one item/domain. Another
    // selected garment (or unspecified pair) cannot consume these earbuds.
    // No raw X latch, no fallback on failed observation, no auto-equipping.
    [[nodiscard]] bool pickup(UseTarget grant,PairRef explicitly_selected,const PickupObservation& o) noexcept {
        if(grant!=UseTarget::pickup||explicitly_selected!=o.pair||owned_||!current(o.frame)||
            !o.current_exact_proxy||!o.same_active_region||!o.visible||!o.in_reach||!o.interaction_still_free_on_foot||
            !std::isfinite(o.distance)||o.distance<0)return false;
        auto* p=find(o.pair);
        if(!p||p->location!=Location::ground||p->ref.revision==std::numeric_limits<std::uint64_t>::max())return false;
        owned_=p->ref.id;p->location=Location::player_owned;++p->ref.revision;
        return true;
    }
};
} // namespace palmetto::pinna
