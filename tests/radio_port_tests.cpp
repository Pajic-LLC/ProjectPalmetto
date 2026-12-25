#include <palmetto/radio_port.hpp>
#include "../game/scene_bindings.hpp"
#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace palmetto;
#if !PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
#error This regression requires the separately reviewed actual radio source header; do not substitute a fake controller.
#endif
#define CHECK(x) do {if(!(x))throw std::runtime_error(std::string(__func__)+":"+std::to_string(__LINE__)+" " #x);}while(false)
namespace {
constexpr std::string_view station_one="00000000-0000-4000-8000-000000000001",station_two="00000000-0000-4000-8000-000000000002";
constexpr std::string_view cue_one="00000000-0000-4000-8000-000000000003",cue_two="00000000-0000-4000-8000-000000000004";
const std::array one={RadioCueSpec{cue_one,"Synthetic one","Fixture"}};
const std::array two={RadioCueSpec{cue_two,"Synthetic two","Fixture"}};
const std::array catalog={RadioStationSpec{station_one,"One",one,0},RadioStationSpec{station_two,"Two",two,0}};
struct Host {
    sdk::HostApi api{};std::array<bool,5> bound{};std::array<float,5> gains{};
    unsigned unavailable=0,control_fail=0,writes=0;
    Host(){api.context=this;
        api.read_audio=[](void* p,sdk::EntityId id,sdk::AudioSnapshot* out) noexcept {auto& h=*static_cast<Host*>(p);const auto n=id.bytes[15];if(n<1||n>4)return sdk::Result::not_found;*out={};out->gain=h.gains[n];out->playing=h.bound[n]?1:0;out->pitch=1;return sdk::Result::success;};
        api.bind_audio_program=[](void* p,sdk::EntityId id,const sdk::EntityId*,std::uint32_t count,std::uint64_t) noexcept {auto& h=*static_cast<Host*>(p);const auto n=id.bytes[15];if(n<1||n>2||count!=1||h.bound[n])return sdk::Result::invalid_argument;h.bound[n]=true;return sdk::Result::success;};
        api.set_audio_program_listener_relative=[](void* p,sdk::EntityId id,std::uint32_t value) noexcept {auto& h=*static_cast<Host*>(p);auto n=id.bytes[15];return n>0&&n<3&&h.bound[n]&&value==1?sdk::Result::success:sdk::Result::invalid_argument;};
        api.read_audio_program=[](void* p,sdk::EntityId id,sdk::AudioProgramSnapshot* out) noexcept {auto& h=*static_cast<Host*>(p);const auto n=id.bytes[15];if(n>4||!h.bound[n])return sdk::Result::not_found;if(n==h.unavailable)return sdk::Result::unavailable;*out={};out->cue_count=1;out->cycle_frames=100;return sdk::Result::success;};
        api.control_audio=[](void* p,sdk::EntityId id,float gain,float pitch,std::uint32_t playing,std::uint32_t restart) noexcept {auto& h=*static_cast<Host*>(p);const auto n=id.bytes[15];if(n>4||!h.bound[n]||pitch!=1||playing!=1||restart)return sdk::Result::invalid_argument;++h.writes;if(n==h.control_fail)return sdk::Result::unavailable;h.gains[n]=gain;return sdk::Result::success;};
    }
};
void test_nonmutating_target_failure_retains_receiver(){
    Host h;RadioPort port;auto spec=palmetto_scene_spec();spec.own_radio=catalog;const auto roles=*resolve_roles(spec);
    CHECK(port.start(&h.api,spec,roles));KeyboardIntent keys{};keys.radio_next=true;
    port.update(&h.api,true,{},keys);CHECK(port.enabled()&&h.gains[1]==1&&h.gains[2]==0);
    const auto writes=h.writes;h.unavailable=2;port.update(&h.api,true,{},keys);
    CHECK(port.enabled()&&h.gains[1]==1&&h.gains[2]==0&&h.writes==writes);
    port.cancel(&h.api);CHECK(port.enabled()&&h.gains[1]==0&&h.writes>writes);
    const auto after=h.writes;port.release_after_stop();CHECK(!port.enabled()&&h.writes==after);
}
void test_pad_hover_no_tune_until_confirmation_and_off(){
    Host h;RadioPort port;auto spec=palmetto_scene_spec();spec.own_radio=catalog;const auto roles=*resolve_roles(spec);
    CHECK(port.start(&h.api,spec,roles));KeyboardIntent keys{};keys.radio_next=true;
    port.update(&h.api,true,{},keys);CHECK(h.gains[1]==1&&h.gains[2]==0);
    PadRouter input;PadSample p;p.connected=true;p.observed_edges=true;
    auto update=[&](std::uint32_t buttons,Planar look={}){
        p.pressed=buttons&~p.observed_buttons;p.released=p.observed_buttons&~buttons;
        p.observed_buttons=buttons;p.radio_hold=(buttons&pad_edge(PadEdge::radio))!=0;
        p.radio_off=(buttons&pad_edge(PadEdge::x))!=0;p.b=(buttons&pad_edge(PadEdge::b))!=0;p.look=look;
        p.observed_neutral=!buttons&&!p.pressed&&!p.released&&magnitude(look)<=.15F;
        const auto intent=input.step(p,true,true,true);port.update(&h.api,true,intent,{});
        return intent;
    };
    (void)update(0);(void)update(0);const auto before=h.writes;
    auto intent=update(pad_edge(PadEdge::radio),{1,0});CHECK(intent.radio_open&&h.gains[1]==1&&h.gains[2]==0&&h.writes==before);
    intent=update(pad_edge(PadEdge::radio)|pad_edge(PadEdge::b),{1,0});CHECK(intent.radio_cancel&&h.gains[1]==1&&h.writes==before);
    (void)update(0);intent=update(pad_edge(PadEdge::radio),{1,0});CHECK(intent.radio_open&&h.writes==before);
    intent=update(0);CHECK(intent.radio_confirm&&h.gains[1]==0&&h.gains[2]==1);
    intent=update(pad_edge(PadEdge::x));CHECK(intent.radio_off&&h.gains[1]==0&&h.gains[2]==0);
    // Real short selector tap with no observed held interval cannot open or tune.
    (void)update(0);p.pressed=p.released=pad_edge(PadEdge::radio);p.observed_buttons=0;p.radio_hold=false;
    const auto after=h.writes;intent=input.step(p,true,true,true);port.update(&h.api,true,intent,{});
    CHECK(!intent.radio_open&&!intent.radio_confirm&&h.writes==after);
}
void test_mutating_fault_closes_and_stop_does_not_write(){
    Host h;RadioPort port;auto spec=palmetto_scene_spec();spec.own_radio=catalog;const auto roles=*resolve_roles(spec);
    CHECK(port.start(&h.api,spec,roles));KeyboardIntent keys{};keys.radio_next=true;
    port.update(&h.api,true,{},keys);CHECK(h.gains[1]==1);
    h.control_fail=2;port.update(&h.api,true,{},keys);
    CHECK(!port.enabled()&&h.gains[1]==0&&h.gains[2]==0);
    const auto writes=h.writes;port.release_after_stop();CHECK(h.writes==writes);
}
}
int main(){try{test_nonmutating_target_failure_retains_receiver();test_mutating_fault_closes_and_stop_does_not_write();test_pad_hover_no_tune_until_confirmation_and_off();}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}std::cout<<"3 actual radio source port synthetic ownership cases passed (no audio)\n";}
