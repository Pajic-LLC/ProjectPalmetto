#pragma once
#include "palmetto_smoke_wire.hpp"
#define PALMETTO_SYNTHETIC_SMOKE_OBSERVER 1
// Included only by the intentionally staged test module. Observes actual
// contextual intent, command receipts and NPC reaction state; no mutation.
namespace palmetto_smoke { extern Record state; }
inline void palmetto_observe_synthetic_tick(
    const palmetto::ContextIntent& out,const palmetto::vice_bridge::MotionReceipt& motion,
    const std::array<palmetto::NpcReactionPhase,8>& npcs,bool accepted) noexcept {
    using namespace palmetto_smoke;
    ++state.observations;state.focus=out.focus.target;
    state.charging=out.charging;state.charge=out.charge_fraction;
    state.strike_kind=static_cast<unsigned>(out.strike.kind);
    state.strike_phase=static_cast<unsigned>(out.strike.phase);
    state.strength=out.strike.strength;
    if(out.strike.reaction){
        state.reaction=1;state.reaction_style=static_cast<unsigned>(out.strike.reaction->style);
        state.reaction_target=out.strike.reaction->target;
    }
    state.accepted=accepted;
    for(unsigned n=0;n<npcs.size();++n)state.npc_phase[n]=static_cast<unsigned>(npcs[n]);
    state.jump_speed=out.movement.jump_speed;
    state.jump_accepted=out.movement.jump_speed>0&&motion.character_attempted&&motion.character==palmetto::sdk::Result::success;
    state.mount_attempted=motion.mount_attempted;state.mount_ok=motion.mount_attempted&&motion.mount==palmetto::sdk::Result::success;
    state.camera_mode=static_cast<unsigned>(out.movement.camera);
}
