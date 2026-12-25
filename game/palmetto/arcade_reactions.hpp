#pragma once
#include "locomotion.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <limits>

namespace palmetto {
// Cartoon game interaction only. The host supplies already resolved synthetic
// or scene NPC overlaps; no geometry, damage, injury, weapon or force model.
using NpcId=std::uint32_t;
struct NpcOverlap { NpcId id=0; bool overlapping=false, accepts_reaction=false; };
using NpcOverlaps=std::array<NpcOverlap,8>;
enum class KickPhase : std::uint8_t { idle, windup, accent, recovery };
enum class ReactionStyle : std::uint8_t { punch_stagger, kick_soft, kick_comic_recoil };
struct ReactionEvent { std::uint64_t sequence=0; NpcId target=0; ReactionStyle style=ReactionStyle::punch_stagger; float strength=0; unsigned combo=1; };
struct KickIntent {
    KickPhase phase=KickPhase::idle;
    bool lock_motion=false;
    std::optional<ReactionEvent> reaction;
};
struct KickParameters {
    unsigned windup_ticks=8,recovery_ticks=20,cycle_cooldown=32;
};
inline bool valid(KickParameters p) noexcept {
    return p.windup_ticks>=1&&p.windup_ticks<=600&&p.recovery_ticks>=1&&p.recovery_ticks<=600&&
        p.cycle_cooldown>=p.windup_ticks+1+p.recovery_ticks&&p.cycle_cooldown<=1200;
}
// Convert only an explicitly inspected cartoon animation marker to fixed ticks.
// Missing or invalid marker cannot silently invent a hit frame.
inline std::optional<KickParameters> timing_from_reviewed_clip(double duration,std::optional<double> accent,unsigned extra_cooldown_ticks=0) noexcept {
    if(!accent||!std::isfinite(duration)||!std::isfinite(*accent)||duration<=0||duration>5||*accent<=0||*accent>=duration||extra_cooldown_ticks>600)return std::nullopt;
    const auto total=std::lround(duration*120.0),windup=std::lround(*accent*120.0);
    if(windup<1||total-windup-1<1)return std::nullopt;
    KickParameters p{static_cast<unsigned>(windup),static_cast<unsigned>(total-windup-1),static_cast<unsigned>(total)+extra_cooldown_ticks};
    if(!valid(p))return std::nullopt;
    return p;
}
class ArcadeKick {
    KickParameters timing_;
    KickPhase phase_=KickPhase::idle;
    unsigned remaining_=0,cooldown_=0;
    std::uint64_t sequence_=0;
public:
    explicit ArcadeKick(KickParameters timing={}) : timing_(timing) {if(!valid(timing_))throw std::invalid_argument("invalid arcade cue timing");}
    KickIntent step(bool ready,bool bracing,bool pressed,const NpcOverlaps& overlaps) noexcept {
        if(cooldown_>0)--cooldown_;
        if(!ready){phase_=KickPhase::idle;remaining_=0;return {};}
        if(phase_==KickPhase::idle){
            if(pressed&&bracing&&cooldown_==0&&sequence_<std::numeric_limits<std::uint64_t>::max()){
                phase_=KickPhase::windup;remaining_=timing_.windup_ticks;cooldown_=timing_.cycle_cooldown;
            }
        }else if(phase_==KickPhase::windup){
            if(--remaining_==0){
                phase_=KickPhase::accent;
                // One single comic reaction, deterministic under reordered or
                // duplicate provider events. No attempt to steer/hit real entities.
                NpcId selected=0;
                for(const auto& npc:overlaps){
                    if(!npc.id||!npc.overlapping||!npc.accepts_reaction)continue;
                    const bool contradictory=std::any_of(overlaps.begin(),overlaps.end(),[&](const auto& other){
                        return other.id==npc.id&&(!other.overlapping||!other.accepts_reaction);
                    });
                    if(!contradictory&&(!selected||npc.id<selected))selected=npc.id;
                }
                ++sequence_;
                KickIntent out{phase_,true,std::nullopt};
                if(selected)out.reaction=ReactionEvent{sequence_,selected,ReactionStyle::kick_soft,0,1};
                return out;
            }
        }else if(phase_==KickPhase::accent){
            phase_=KickPhase::recovery;remaining_=timing_.recovery_ticks;
        }else if(--remaining_==0)phase_=KickPhase::idle;
        return {phase_,phase_!=KickPhase::idle,std::nullopt};
    }
};
enum class NpcReactionPhase : std::uint8_t { normal, stagger, flee, recover, comic_recoil };
class NpcReaction {
    NpcId id_;
    NpcReactionPhase phase_=NpcReactionPhase::normal;
    unsigned remaining_=0;
    std::uint64_t last_sequence_=0;
    float strength_=0;
    unsigned last_combo_=0;ReactionStyle last_style_=ReactionStyle::punch_stagger;
public:
    explicit NpcReaction(NpcId id) : id_(id) {if(!id)throw std::invalid_argument("null NPC identity");}
    bool accepts_reaction() const noexcept { return phase_==NpcReactionPhase::normal||
        (phase_==NpcReactionPhase::stagger&&last_style_==ReactionStyle::punch_stagger&&last_combo_<3&&remaining_<=10); }
    NpcReactionPhase phase() const noexcept {return phase_;}
    float reaction_strength() const noexcept {return strength_;}
    bool apply(ReactionEvent event) noexcept {
        if(event.target!=id_||event.sequence<=last_sequence_||!std::isfinite(event.strength)||event.strength<0||event.strength>1||
           (event.style!=ReactionStyle::punch_stagger&&event.style!=ReactionStyle::kick_soft&&event.style!=ReactionStyle::kick_comic_recoil))return false;
        last_sequence_=event.sequence;
        if(!accepts_reaction())return false;
        if(phase_!=NpcReactionPhase::normal&&(event.style!=ReactionStyle::punch_stagger||event.combo!=last_combo_+1||event.combo>3))return false;
        last_style_=event.style;last_combo_=event.combo;
        strength_=event.strength;phase_=event.style==ReactionStyle::kick_comic_recoil?NpcReactionPhase::comic_recoil:NpcReactionPhase::stagger;
        remaining_=18;return true;
    }
    NpcReactionPhase step() noexcept {
        if(phase_==NpcReactionPhase::normal)return phase_;
        if(--remaining_!=0)return phase_;
        switch(phase_){
            case NpcReactionPhase::comic_recoil:
            case NpcReactionPhase::stagger:phase_=NpcReactionPhase::flee;remaining_=120;break;
            case NpcReactionPhase::flee:phase_=NpcReactionPhase::recover;remaining_=24;break;
            case NpcReactionPhase::recover:phase_=NpcReactionPhase::normal;strength_=0;last_combo_=0;break;
            case NpcReactionPhase::normal:break;
        }
        return phase_;
    }
};
struct PrototypeIntent { MovementIntent movement; KickIntent kick; };
class PrototypeSession {
    Locomotion locomotion_;
    ArcadeKick kick_;
public:
    explicit PrototypeSession(Parameters p={},KickParameters timing={}) : locomotion_(p),kick_(timing) {}
    PrototypeIntent step(InputFrame input,const CharacterObservation& observed,const NpcOverlaps& overlaps={}) noexcept {
        const bool ready=input.focused&&settled(observed);
        // A pending vehicle entry wins over a newly requested kick. Once in a
        // cartoon kick cycle, suppress new hop/entry until recovery or loss of support.
        const KickIntent kick=kick_.step(ready,input.tail_brace,input.kick_pressed&&!input.interact_pressed,overlaps);
        if(kick.lock_motion){input.move={};input.tail_brace=true;input.hop_pressed=false;input.interact_pressed=false;}
        auto move=locomotion_.step(input,observed);
        if(kick.lock_motion){
            switch(kick.phase){
                case KickPhase::windup:move.cue=MotionCue::kick_windup;break;
                case KickPhase::accent:move.cue=MotionCue::kick_accent;break;
                case KickPhase::recovery:move.cue=MotionCue::kick_recover;break;
                case KickPhase::idle:break;
            }
        }
        return {move,kick};
    }
};
} // namespace palmetto
