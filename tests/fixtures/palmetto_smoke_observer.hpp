#pragma once
// Synthetic host test only, included explicitly with -Itests/fixtures.
#define PALMETTO_SYNTHETIC_SMOKE_OBSERVER
inline unsigned interaction_test_accepted_events=0;
inline void palmetto_observe_synthetic_tick(const palmetto::ContextIntent&,
    const palmetto::vice_bridge::MotionReceipt&,
    const std::array<palmetto::NpcReactionPhase,8>&,bool accepted) noexcept {
    interaction_test_accepted_events+=accepted?1U:0U;
}
