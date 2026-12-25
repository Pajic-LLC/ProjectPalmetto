#pragma once
#include <new>
// Synthetic labels only, no audio or private station identities, fixture not
// staged with any ordinary runtime. Actual module source is copied unchanged.
#define palmetto_scene_spec palmetto_neutral_base_scene
#include <scene_bindings.hpp>
#undef palmetto_scene_spec
namespace synthetic_radio {
using namespace palmetto;
inline constexpr std::array outputs={
    "40000000-0000-4000-8000-000000000001","40000000-0000-4000-8000-000000000002"};
inline constexpr std::array cues={
    RadioCueSpec{"40000000-0000-4000-8000-000000000003","Fixture A1","Test One"},
    RadioCueSpec{"40000000-0000-4000-8000-000000000004","Fixture A2","Test Two"},
    RadioCueSpec{"40000000-0000-4000-8000-000000000005","Fixture B1","Test Three"},
    RadioCueSpec{"40000000-0000-4000-8000-000000000006","Fixture B2","Test Four"}};
inline const std::array catalogue={RadioStationSpec{outputs[0],"Fixture A",std::span(cues).subspan(0,2),10},
                                  RadioStationSpec{outputs[1],"Fixture B",std::span(cues).subspan(2,2),60}};
inline constexpr std::array<radio_display::Selection,8> slots={0,std::nullopt,1,std::nullopt,std::nullopt,std::nullopt,std::nullopt,std::nullopt};
inline constexpr std::array<radio_display::Selection,3> duplicate_slots={0,0,1};
inline bool duplicate=false,with_radio=true,local_source=false,mixed_source=false;
inline constexpr std::string_view probe="40000000-0000-4000-8000-000000000007";
inline constexpr std::array<radio_display::Selection,8> local_slots={0,std::nullopt,1,std::nullopt,2,std::nullopt,3,std::nullopt};
inline constexpr std::array<std::string_view,4> local_labels={"Fixture A","Fixture B","Fixture C","Fixture D"};
struct LocalWitness {
    unsigned factories=0,prepares=0,routes=0,switches=0,closes=0,destructs=0;
    bool partial=false,close_failure=false,route_failure=false,audible=false;
    unsigned missing=0;
    radio_display::Selection selected{};
    std::uint64_t clock=0;
};
inline LocalWitness local{};
class FixtureProvider final:public radio_display::LocalProvider {
public:
    ~FixtureProvider() override{++local.destructs;}
    bool prepare() noexcept override{++local.prepares;return true;}
    std::size_t station_count() const noexcept override{return local.partial?3:4;}
    std::size_t cue_count(radio_display::Station i) const noexcept override{return i<4?2:0;}
    std::string_view station_label(radio_display::Station i) const noexcept override{return i<4?local_labels[i]:std::string_view{};}
    std::optional<radio_display::Track> observe(radio_display::Station i) const noexcept override {
        if(i>=4||local.missing==i+1)return {};
        sdk::AudioProgramSnapshot p{};p.cue_count=2;p.cycle_frames=100;p.program_frame=(local.clock+i*17)%100;p.cue_index=p.program_frame>=50?1:0;p.cue_frame=p.program_frame%50;
        return radio_display::Track{i,local_labels[i],p.cue_index?"Fixture second":"Fixture first","Fixture source",p,local.audible&&local.selected==i?.85F:0,44100};
    }
    bool set_receiver(radio_display::Selection selected,bool audible) noexcept override {
        ++local.routes;if(local.route_failure)return false;
        if(selected!=local.selected)++local.switches;
        local.selected=selected;local.audible=audible;return true;
    }
    bool close() noexcept override{++local.closes;if(local.close_failure)return false;local.audible=false;return true;}
};
inline std::unique_ptr<radio_display::LocalProvider> create_provider() noexcept {
    ++local.factories;return std::unique_ptr<radio_display::LocalProvider>(new(std::nothrow) FixtureProvider);
}
struct Observed {radio_display::Snapshot state{};std::uint64_t count=0;bool labels_ok=false,metadata_ok=false,preview_ok=false;};
inline Observed seen{};
inline void observe(const radio_display::Snapshot& snapshot) noexcept {
    ++seen.count;
    // The production observer borrows strings. Test receipt keeps only scalar
    // state and checks labels now, never dereferences expired string views.
    seen.labels_ok=snapshot.available&&snapshot.slot_count==8&&snapshot.slots[0].label=="Fixture A"&&snapshot.slots[2].label=="Fixture B"&&snapshot.slots[1].label.empty();
    const auto check=[](const radio_display::Track& t) noexcept {
        if(local_source)return t.station<4&&t.label==local_labels[t.station]&&t.sample_rate==44100&&t.program.cue_index<2;
        return t.station<2&&t.program.cue_index<2&&t.label==catalogue[t.station].label&&
            t.title==catalogue[t.station].cues[t.program.cue_index].title&&t.creator==catalogue[t.station].cues[t.program.cue_index].creator;
    };
    seen.metadata_ok=snapshot.current&&check(*snapshot.current);seen.preview_ok=snapshot.preview&&check(*snapshot.preview);
    seen.state=snapshot;
    for(auto& slot:seen.state.slots)slot.label={};
    for(auto* track:{&seen.state.current,&seen.state.preview})if(*track){(*track)->label={};(*track)->title={};(*track)->creator={};}
}
}
inline palmetto::SceneSpec palmetto_scene_spec() noexcept {
    using namespace synthetic_radio;
    // Fabricated clip receipts, not an installed hero model or a real scene.
    static const std::array clips={NamedClip{"Idle",3,3},NamedClip{"Hop",1,.6},NamedClip{"Hop_Fast",2,.467},NamedClip{"Lean_Back",9,3},NamedClip{"Tail_Kick",5,2.5},NamedClip{"Box",0,2.8},
      NamedClip{"Tail_Kick_Anticipate_Low",12,.25},NamedClip{"Tail_Kick_Anticipate_Full",13,.25},NamedClip{"Tail_Kick_Tap",15,1.0},NamedClip{"Tail_Kick_Release",16,1.12},NamedClip{"Box_Quick",17,.74}};
    auto s=palmetto_neutral_base_scene();s.neutral_fixture=false;s.reviewed_rig_geometry=true;s.reviewed_static_charge_pair=true;s.cooked_rig=clips;s.disable_interactions=true;
    StrikeParameters t;t.tap={50,69,120};t.kick={30,103,134};t.punch_windup=28;t.punch_recovery=60;t.punch_cooldown=89;s.inspected_timing=t;
    if(with_radio){
        if(local_source){s.local_radio={&create_provider,4,probe};s.radio_wheel_slots=local_slots;if(mixed_source)s.own_radio=catalogue;}
        else{s.own_radio=catalogue;s.radio_wheel_slots=duplicate?std::span<const radio_display::Selection>(duplicate_slots):std::span<const radio_display::Selection>(slots);}
        s.radio_observer=&observe;
    }
    return s;
}
