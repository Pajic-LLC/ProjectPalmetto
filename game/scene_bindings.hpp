#pragma once
#include "palmetto/scene_roles.hpp"

// NEW neutral source fixture IDs only. Private staging must generate its own
// binding header after explicit scene admission. Never put private IDs here.
inline palmetto::SceneSpec palmetto_scene_spec() noexcept {
    palmetto::SceneSpec s{};s.neutral_fixture=true;
    s.project="a2cdfdf3-6cd6-5b14-ab10-0b71f185f61d";
    s.environment="209a209f-3796-5790-9afc-7861030106e1";
    s.spawn="957dbcc9-1c9a-5ed4-8c43-3f3f370b854e";
    s.actor="01e897f3-5206-5707-b6e6-c01b5f54ad8c";
    s.camera="67ce813c-4e59-58e1-a058-ef7ba68e0086";
    s.vehicle="68614905-9e75-5be5-b366-1275686b8409";
    s.npcs[0]="6c46d2e3-0279-5271-91b1-53f4b75fda68";
    s.npcs[1]="de4b9dd6-a7e9-5efd-b38d-3e38a979858a";
    s.seat_anchor={0,0.05F,0};s.exit_anchor={1.9F,-0.35F,0.2F};s.cabin_eye={0,0.75F,0.15F};
    s.mount_reach=2.6F;s.exit_speed=0.8F;s.exit_drop=0.6F;s.actor_eye_height=1.2F;
    // No rig, music, radio catalog, timing marker, or private scene in neutral fixture.
    return s;
}
