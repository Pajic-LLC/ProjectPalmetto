#include "trace_wire.hpp"
#include <vice/jobs/jobs.hpp>
#include <vice/platform/dynamic_library.hpp>
#include <vice/project/project.hpp>
#include <vice/rigid_body/authored_simulation.hpp>
#include <vice/runtime/gameplay_clock.hpp>
#include <vice/runtime/module_loader.hpp>
#include <vice/presentation/system.hpp>
#include <vice/world/snapshot_file.hpp>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <limits>
#include <string>
#include <string_view>
namespace {
using namespace vice;
world::PersistentId id(std::string_view s){return *world::PersistentId::parse(s);}
const auto actor=id("01e897f3-5206-5707-b6e6-c01b5f54ad8c");
const auto camera=id("67ce813c-4e59-58e1-a058-ef7ba68e0086");
const auto car=id("68614905-9e75-5be5-b366-1275686b8409");
const auto npc=id("6c46d2e3-0279-5271-91b1-53f4b75fda68");
const auto project_id=project::ProjectId::parse("a2cdfdf3-6cd6-5b14-ab10-0b71f185f61d");
int fail(const char* message){std::cerr<<"NEUTRAL_TRACE_BLOCKED "<<message<<'\n';return 2;}
template<class P> void xyz(std::ostream& out,const P& p){out<<'['<<p.x<<','<<p.y<<','<<p.z<<']';}
template<class P> bool finite(const P& p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
}
int main(int argc,char** argv){
    using namespace vice;
    using namespace palmetto_smoke;
    if(argc!=7)return fail("usage: manifest cooked-world module trace-file scenario cooked-root");
    const std::string scenario_arg=argv[5];
    if(scenario_arg.size()!=1||scenario_arg[0]<'0'||scenario_arg[0]>'4')return fail("scenario");
    const unsigned scenario=static_cast<unsigned>(scenario_arg[0]-'0');
    const auto manifest=project::load_manifest(argv[1]);
    const auto snapshot=world::load_world_snapshot(argv[2]);
    if(!manifest.manifest||manifest.manifest->id!=project_id||manifest.manifest->game_target!="palmetto-neutral"||!snapshot.snapshot)
        return fail("actual neutral manifest/cooked world not loadable");
    // This exact generated fixture contains no authored media. Never use this
    // driver to open another map or substitute private content.
    if(snapshot.snapshot->entities.size()!=8||snapshot.snapshot->regions.size()!=1)
        return fail("neutral fixture size");
    for(const auto& e:snapshot.snapshot->entities)if(e.audio_emitter)return fail("neutral fixture contains unexpected media");
    world::World w;
    if(!w.restore(*snapshot.snapshot))return fail("restore cooked world");
    const auto aid=w.find(actor),cid=w.find(camera),vid=w.find(car),nid=w.find(npc);
    if(!aid||!cid||!vid||!nid||w.primary_camera()!=cid||!w.vehicle(*vid))return fail("real roles missing");
    jobs::Scheduler jobs{jobs::SchedulerConfig{.worker_count=1}};
    rigid_body::AuthoredSimulation physics;
    std::string diagnostics;
    if(!physics.reset(w,jobs,&diagnostics)){std::cerr<<diagnostics<<'\n';return fail("physics reset");}
    presentation::System presentation;
    if(!presentation.reset(w,argv[6],&diagnostics)){std::cerr<<diagnostics<<'\n';return fail("presentation reset");}
    auto image=platform::DynamicLibrary::load(argv[3],&diagnostics);
    if(!image)return fail("load trace module image");
    using Begin=bool(*)(std::uint32_t,std::uint32_t) noexcept;
    using Read=bool(*)(Record*,std::uint32_t) noexcept;
    auto begin=reinterpret_cast<Begin>(image->symbol("palmetto_smoke_begin_tick",&diagnostics));
    auto read=reinterpret_cast<Read>(image->symbol("palmetto_smoke_read",&diagnostics));
    if(!begin||!read)return fail("explicit fixture hooks absent");
    auto game=runtime::load_game_module(argv[3]);
    if(!game)return fail("VICE actual module load rejected");
    runtime::GameModuleLifecycle life{*game.module,{*manifest.manifest,w,&physics,&presentation}};
    if(!life.start())return fail("VICE actual module start rejected");
    if(std::filesystem::exists(argv[4]))return fail("trace must be new");
    std::ofstream out(argv[4]);if(!out)return fail("trace open");
    out<<std::setprecision(std::numeric_limits<double>::max_digits10);
    constexpr auto dt=runtime::GameplayClock::seconds_per_tick;
    for(unsigned tick=0;tick<tick_counts[scenario];++tick){
        if(!begin(scenario,tick)||!w.advance_world_clock(dt))return fail("world clock or trace input");
        // Same order as run_native_game: world clock -> actual module update ->
        // physics -> presentation -> frame/local view. No substitute HostApi.
        life.update(dt);
        Record r;
        if(!read(&r,sizeof(r))||r.version!=1||r.scenario!=scenario||r.tick!=tick||r.pad_samples!=1||r.observations!=1)
            return fail("missing/duplicate scripted sample or actual module observation");
        if(!physics.step(&diagnostics)){std::cerr<<diagnostics<<'\n';return fail("physics tick");}
        if(!presentation.advance_timed(dt,dt,&diagnostics)){std::cerr<<diagnostics<<'\n';return fail("presentation tick");}
        render::Color color{};life.frame(color);
        const auto ap=w.spatial_state(*aid),cp=w.spatial_state(*cid),np=w.spatial_state(*nid),vp=w.spatial_state(*vid);
        const auto character=physics.character(actor),ncharacter=physics.character(npc);
        const auto attachment=w.character_attachment(*aid);
        const auto v=physics.vehicle(car);
        if(!ap||!cp||!np||!vp||!ncharacter||!v||(!character&&!attachment)||
           !finite(ap->global_position)||!finite(cp->global_position)||!finite(np->global_position)||
           !finite(ncharacter->state.velocity)||!std::isfinite(v->forward_speed)||
           (character&&!finite(character->state.velocity))||!std::isfinite(r.charge)||!std::isfinite(r.strength))
            return fail("invalid actual observed physics state");
        const auto view=life.resolve_local_view();
        const auto expected=input(scenario,tick);
        out<<"{\"scenario\":"<<scenario<<",\"tick\":"<<tick<<",\"clock\":"<<w.world_clock().ticks
           <<",\"physics_step\":"<<physics.coordinator().step_index()
           <<",\"samples\":"<<r.pad_samples<<",\"observations\":"<<r.observations
           <<",\"a\":"<<static_cast<unsigned>(expected.a)<<",\"b\":"<<static_cast<unsigned>(expected.b)
           <<",\"y\":"<<static_cast<unsigned>(expected.y)<<",\"view\":"<<static_cast<unsigned>(expected.view)
           <<",\"lt\":"<<expected.lt<<",\"radio_hold\":"<<static_cast<unsigned>(expected.radio_hold)
           <<",\"focus\":"<<r.focus<<",\"charging\":"<<r.charging<<",\"charge\":"<<r.charge
           <<",\"kind\":"<<r.strike_kind<<",\"phase\":"<<r.strike_phase<<",\"strength\":"<<r.strength
           <<",\"reaction\":"<<r.reaction<<",\"reaction_style\":"<<r.reaction_style<<",\"reaction_target\":"<<r.reaction_target
           <<",\"accepted\":"<<r.accepted<<",\"npc_phase\":"<<r.npc_phase[0]<<",\"npc2_phase\":"<<r.npc_phase[1]
           <<",\"jump_accepted\":"<<r.jump_accepted<<",\"jump_speed\":"<<r.jump_speed
           <<",\"mount_attempted\":"<<r.mount_attempted<<",\"mount_ok\":"<<r.mount_ok
           <<",\"camera_mode\":"<<r.camera_mode<<",\"local_view\":"<<static_cast<unsigned>(bool(view))
           <<",\"attached\":"<<static_cast<unsigned>(attachment&&attachment->carrier==car)
           <<",\"supported\":"<<static_cast<unsigned>(character&&character->state.ground_state==rigid_body::CharacterGroundState::grounded)
           <<",\"vy\":"<<(character?character->state.velocity.y:0.0F)
           <<",\"car_speed\":"<<v->forward_speed<<",\"actor_position\":";xyz(out,ap->global_position);
        out<<",\"camera_position\":";xyz(out,cp->global_position);out<<",\"npc_position\":";xyz(out,np->global_position);
        out<<",\"npc_velocity\":";xyz(out,ncharacter->state.velocity);
        out<<",\"radio_program\":null}\n";
        if(!out)return fail("trace write");
    }
    life.stop();
    out.close();if(!out)return fail("trace close");
    std::cout<<"NEUTRAL ACTUAL HOST TRACE COMPLETE (no renderer, native gamepad, rig or radio media)\n";
}
