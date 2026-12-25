#pragma once
#include "arcade_reactions.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>

namespace palmetto::red_roo {
// Fictional, nonredeemable in-game money only. RED ROO is an original
// fictional product. No real payment, vendor account, or asset dependency.
inline constexpr std::uint32_t starting_cash_cents=1200;
inline constexpr std::uint32_t price_cents=300;
inline constexpr std::uint32_t cash_cap_cents=1'000'000;
inline constexpr std::uint32_t ticks_per_second=120;
inline constexpr std::uint32_t duration_ticks=15*ticks_per_second;
inline constexpr std::uint32_t taper_ticks=2*ticks_per_second;
inline constexpr float maximum_speed_multiplier=1.20F;
inline constexpr float maximum_hop_launch_multiplier=1.12F; // ~25% ideal ballistic height
inline constexpr float maximum_comic_strength_multiplier=1.20F;
inline constexpr std::uint32_t maximum_score_bonus_percent=25;
inline constexpr float vending_reach=1.6F,transaction_speed_limit=1.5F;
static_assert(price_cents>0&&starting_cash_cents<=cash_cap_cents&&taper_ticks>0&&taper_ticks<duration_ticks);

using SceneGeneration=std::uint64_t;
using UpdateOrdinal=std::uint64_t;
using VendingId=std::uint64_t;

// The common game interaction arbiter alone grants this action. A selected
// garment, vehicle, radio, focus or other owner supplies none. Do not choose
// a vendor or change input ownership merely because an X edge exists.
enum class Grant : std::uint8_t { none, purchase, drink };
struct VendingOffer {
    VendingId id=0;
    bool unique_authored_red_roo=false,same_active_region=false,visible=false;
    float distance_metres=0;
};
[[nodiscard]] inline bool usable(const VendingOffer& offer) noexcept {
    return offer.id&&offer.unique_authored_red_roo&&offer.same_active_region&&offer.visible&&
        std::isfinite(offer.distance_metres)&&offer.distance_metres>=0&&offer.distance_metres<=vending_reach;
}
struct Context {
    CharacterObservation character{};
    ControlOwner owner=ControlOwner::none;
    bool input_active=false,focused=false,device_lost=false;
    bool free_on_foot=false,mount_requested=false;
    // A one-tick command emitted only by the exclusive shared X arbiter.
    Grant grant=Grant::none;
    VendingOffer offer{};
};
[[nodiscard]] inline bool interaction_ready(const Context& c) noexcept {
    return c.input_active&&c.focused&&!c.device_lost&&c.owner==ControlOwner::character&&
        c.free_on_foot&&!c.mount_requested&&settled(c.character)&&
        std::abs(c.character.vertical_velocity)<=.15F&&magnitude(c.character.measured_velocity)<=transaction_speed_limit;
}
enum class Outcome : std::uint8_t {
    none,ignored_tick,context_unavailable,unavailable_vendor,insufficient_cash,slot_full,no_drink,boost_active,purchased,drank
};
struct Receipt {
    Outcome outcome=Outcome::none;
    bool x_consumed=false;
    VendingId vendor=0;
    std::uint32_t paid_cents=0;
};
struct Snapshot {
    SceneGeneration scene=0;
    std::uint32_t cash_cents=starting_cash_cents;
    bool has_can=false;
    std::uint32_t remaining_ticks=0;
    [[nodiscard]] bool active() const noexcept {return remaining_ticks!=0;}
    [[nodiscard]] float progress() const noexcept {
        return static_cast<float>(std::min(remaining_ticks,duration_ticks))/static_cast<float>(duration_ticks);
    }
    [[nodiscard]] std::uint32_t seconds_left() const noexcept {
        return (std::min(remaining_ticks,duration_ticks)+ticks_per_second-1)/ticks_per_second;
    }
};
class Session final {
    SceneGeneration scene_=0;
    UpdateOrdinal last_update_=0;
    std::uint64_t last_cash_award_=0,last_scored_reaction_=0;
    std::uint32_t cash_=starting_cash_cents,remaining_=0;
    // Single reserved drink slot, not a second garment pouch. Shared inventory
    // adapter must preserve this transaction boundary before future integration.
    bool has_can_=false;

    [[nodiscard]] float strength() const noexcept {
        return static_cast<float>(std::min(remaining_,taper_ticks))/static_cast<float>(taper_ticks);
    }
    [[nodiscard]] float multiplier(float maximum) const noexcept {return 1.F+(maximum-1.F)*strength();}
    [[nodiscard]] static bool valid_reaction(const ReactionEvent& e) noexcept {
        if(!e.sequence||!e.target||!std::isfinite(e.strength)||e.strength<0||e.strength>1)return false;
        // Current CartoonStrikes uses combo=0 for both kick styles; only
        // punches carry combo 1..3. Legacy neutral ArcadeKick emits soft/1.
        switch(e.style){
            case ReactionStyle::punch_stagger:return e.combo>=1&&e.combo<=3;
            case ReactionStyle::kick_soft:return e.combo<=1;
            case ReactionStyle::kick_comic_recoil:return e.combo==0;
        }
        return false;
    }
public:
    [[nodiscard]] Snapshot snapshot() const noexcept {return {scene_,cash_,has_can_,remaining_};}
    [[nodiscard]] float speed_multiplier() const noexcept {return multiplier(maximum_speed_multiplier);}
    [[nodiscard]] float hop_launch_multiplier() const noexcept {return multiplier(maximum_hop_launch_multiplier);}
    [[nodiscard]] float comic_strength_multiplier() const noexcept {return multiplier(maximum_comic_strength_multiplier);}

    // Explicitly called by the game session boundary, not by a device or
    // vending request. Strictly increasing generations reject stale retries.
    // Money and one held can survive; transient boost is reset. The shared
    // arbiter must likewise reset its own neutral-rearm state on scene changes.
    [[nodiscard]] bool begin_scene(SceneGeneration next) noexcept {
        if (!next||next<=scene_) return false;
        scene_=next;last_update_=0;remaining_=0;last_scored_reaction_=0;
        return true;
    }
    [[nodiscard]] bool reset_new_session(SceneGeneration scene) noexcept {
        // A new session still needs a strictly newer generation: otherwise
        // old routed ticks, virtual award IDs and reaction receipts can replay.
        if(!scene||scene<=scene_)return false;
        *this=Session{};scene_=scene;return true;
    }
    // Award from a trusted game-owned event, never external currency. Sequence
    // is session-wide and strictly increasing; invalid/duplicate/overflow
    // requests leave the complete balance and receipt state unchanged.
    [[nodiscard]] bool credit_virtual_award(SceneGeneration scene,std::uint64_t sequence,std::uint32_t cents) noexcept {
        if(!scene_||scene!=scene_||!sequence||sequence<=last_cash_award_||!cents||cents>cash_cap_cents-cash_)
            return false;
        cash_+=cents;last_cash_award_=sequence;return true;
    }
    // One call per accepted 120 Hz gameplay update, not per render callback.
    // A gap in the authoritative ordinal consumes elapsed boost ticks only.
    // Paused simulation does not consume time. Duplicate/stale ordinals never
    // replay a purchase, extend a boost, or change the input latch.
    [[nodiscard]] Receipt step(SceneGeneration scene,UpdateOrdinal tick,const Context& c) noexcept {
        if(!scene_||scene!=scene_||!tick||tick<=last_update_)return {Outcome::ignored_tick};
        const auto elapsed=tick-last_update_;last_update_=tick;
        remaining_=elapsed>=remaining_?0U:remaining_-static_cast<std::uint32_t>(elapsed);
        if(c.grant==Grant::none)return {};
        // The shared arbiter owns raw X, rearming and conflict precedence.
        // Even if late validation fails, its routed edge is consumed: never
        // redirect the same press to a second game subsystem.
        if(!interaction_ready(c))return {Outcome::context_unavailable,true};
        if(c.grant==Grant::purchase){
            if(!usable(c.offer))return {Outcome::unavailable_vendor,true};
            if(has_can_)return {Outcome::slot_full,true};
            if(cash_<price_cents)return {Outcome::insufficient_cash,true};
            // One synchronous mutation, after all checks; no pending payment,
            // callback or partial dispense. Price cannot come from the offer.
            cash_-=price_cents;has_can_=true;
            return {Outcome::purchased,true,c.offer.id,price_cents};
        }
        if(c.grant==Grant::drink){
            if(!has_can_)return {Outcome::no_drink,true};
            if(remaining_)return {Outcome::boost_active,true}; // no stacking, extending or wasting a can
            has_can_=false;remaining_=duration_ticks;
            return {Outcome::drank,true};
        }
        return {Outcome::context_unavailable,true}; // unknown typed grant, fail closed
    }

    // Apply at most once to the existing qualified character MovementIntent,
    // before the normal VICE port. Never reconstruct support, issue a new jump,
    // change mount/camera/animation ownership, steer a car or bypass a brace.
    // The caller still owns focus/modal and native rig/tuning qualification.
    [[nodiscard]] std::optional<MovementIntent> movement(
        MovementIntent intent,const Parameters& base,const CharacterObservation& observed,bool player_movement_allowed) const noexcept {
        if(!valid(base)||!finite(intent.desired)||!std::isfinite(intent.jump_speed)||
            intent.jump_speed<0||intent.jump_speed>base.sprint_hop_speed||
            magnitude(intent.desired)>base.sprint_speed+.001F)return std::nullopt;
        if(!remaining_||!player_movement_allowed||!usable(observed)||observed.attached||
            intent.owner!=ControlOwner::character||!intent.send_character||
            intent.mount!=MountIntent::none||intent.tail_braced)return intent;
        const float scale=speed_multiplier();
        // The existing baseline solver bounds still hold at every setting.
        const float cap=std::min(20.F,base.sprint_speed*scale);
        intent.desired=limited({intent.desired.x*scale,intent.desired.z*scale},cap);
        if(intent.jump_speed>0)
            intent.jump_speed=std::min(12.F,intent.jump_speed*hop_launch_multiplier());
        return intent;
    }
    // Stylized game reaction only. Amplify the existing normalized comic
    // recoil/animation cue, never physical force, damage, target or eligibility.
    [[nodiscard]] std::optional<ReactionEvent> comic_reaction(ReactionEvent event) const noexcept {
        if(!valid_reaction(event))return std::nullopt;
        event.strength=std::min(1.F,event.strength*comic_strength_multiplier());
        return event;
    }
    // Optional game score credit for a genuinely accepted reaction, once per
    // scene-global reaction sequence. Never grant cash or fabricate a strike.
    [[nodiscard]] std::optional<std::uint32_t> score_accepted_reaction(
        SceneGeneration scene,const ReactionEvent& event,bool accepted,std::uint32_t base_points) noexcept {
        if(!scene_||scene!=scene_||!accepted||!valid_reaction(event)||
            event.sequence<=last_scored_reaction_)return std::nullopt;
        const std::uint64_t denominator=100ULL*taper_ticks;
        const std::uint64_t numerator=denominator+maximum_score_bonus_percent*std::min(remaining_,taper_ticks);
        const auto points=static_cast<std::uint64_t>(base_points)*numerator/denominator;
        last_scored_reaction_=event.sequence;
        return static_cast<std::uint32_t>(std::min(points,static_cast<std::uint64_t>(std::numeric_limits<std::uint32_t>::max())));
    }
};
} // namespace palmetto::red_roo
