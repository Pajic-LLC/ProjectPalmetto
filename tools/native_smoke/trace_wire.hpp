#pragma once
#include <cstdint>
#include <type_traits>
// Only used by the explicitly generated private neutral smoke module and driver.
namespace palmetto_smoke {
struct Record {
    std::uint32_t version=1,scenario=0,tick=0,pad_samples=0,observations=0;
    std::uint32_t focus=0,charging=0,strike_kind=0,strike_phase=0,
                  reaction=0,reaction_style=0,reaction_target=0,accepted=0,
                  npc_phase[8]{},jump_accepted=0,mount_attempted=0,mount_ok=0,camera_mode=0;
    float charge=0,strength=0,jump_speed=0;
};
static_assert(std::is_trivially_copyable_v<Record> && std::is_standard_layout_v<Record>);
inline constexpr unsigned case_count=5;
inline constexpr unsigned tick_counts[case_count]={300,300,300,430,400};
struct Input {bool a=false,b=false,y=false,view=false,radio_hold=false,radio_off=false; float lt=0,rt=0,look_x=0,look_z=0;};
constexpr Input input(unsigned scenario,unsigned tick) noexcept {
    Input p{};
    if(scenario==0) p.a=tick==40;
    if(scenario>=1&&scenario<=3) {
        p.lt=(tick>=40)?1.0F:0.0F;
        p.b=scenario==1&&tick==50;
        p.a=(scenario==2&&tick>=50&&tick<52)||(scenario==3&&tick>=50&&tick<180);
    }
    if(scenario==4) {
        p.view=tick==70||tick==100||tick==170||tick==250;
        p.y=tick==130||tick==280;
        p.radio_hold=tick>=200&&tick<220;
        p.look_x=p.radio_hold?1.0F:0.0F;
    }
    return p;
}
} // namespace palmetto_smoke
