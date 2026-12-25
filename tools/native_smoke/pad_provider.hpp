#pragma once
#include "palmetto/context_controls.hpp"
#include "palmetto_smoke_wire.hpp"
#include <vice/runtime/module_api.hpp>
namespace palmetto_smoke {
inline Record state{};
}
extern "C" VICE_GAME_MODULE_EXPORT bool palmetto_smoke_begin_tick(
    std::uint32_t scenario,std::uint32_t tick) noexcept {
    using namespace palmetto_smoke;
    if(scenario>=case_count||tick>=tick_counts[scenario])return false;
    state=Record{};state.scenario=scenario;state.tick=tick;return true;
}
extern "C" VICE_GAME_MODULE_EXPORT bool palmetto_smoke_read(
    palmetto_smoke::Record* out,std::uint32_t size) noexcept {
    if(!out||size!=sizeof(*out))return false;
    *out=palmetto_smoke::state;return true;
}
inline palmetto::PadSample sample_palmetto_native_pad() noexcept {
    using namespace palmetto_smoke;
    ++state.pad_samples;const auto i=input(state.scenario,state.tick);
    palmetto::PadSample p{};
    p.connected=true;p.a=i.a;p.b=i.b;p.y=i.y;p.view=i.view;p.lt=i.lt;p.rt=i.rt;
    p.radio_hold=i.radio_hold;p.radio_off=i.radio_off;p.look={i.look_x,i.look_z};return p;
}
