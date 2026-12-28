#include "palmetto/qualified_tap_contact.hpp"
#include <cstdio>
#include <cstdlib>
namespace tap=palmetto::qualified_tap;namespace sdk=tap::api;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"failed at %d: %s\n",__LINE__,#x);std::abort();}}while(false)
struct Spy {
    unsigned bound=0,requested=0,cancelled=0;float hit_distance=.62F;bool obstructed=false;
    sdk::EntityId source{{1}},target{{2}};sdk::SolidRayQuery last_ray{};
    static sdk::Result bind(void* p,sdk::EntityId a,std::uint32_t slot,const sdk::ClipContactProfile* q)noexcept{
        auto& s=*static_cast<Spy*>(p);CHECK(tap::same(a,s.source)&&slot==0&&q&&q->clip==15&&q->duration==1);
        CHECK(q->first_tick==0&&q->end_tick==120&&q->from_node==37&&q->to_node==38&&q->half_extent*std::sqrt(3.F)<q->surface_clearance);
        ++s.bound;return sdk::Result::success;
    }
    static sdk::Result request(void* p,sdk::EntityId a,std::uint32_t slot,sdk::EntityId b)noexcept{
        auto& s=*static_cast<Spy*>(p);CHECK(tap::same(a,s.source)&&tap::same(b,s.target)&&slot==0);++s.requested;return sdk::Result::success;
    }
    static sdk::Result cancel(void* p,sdk::EntityId a)noexcept{
        auto& s=*static_cast<Spy*>(p);CHECK(tap::same(a,s.source));++s.cancelled;return sdk::Result::success;
    }
    static sdk::Result ray(void* p,const sdk::SolidRayQuery* q,sdk::SolidRaySnapshot* out)noexcept{
        auto& s=*static_cast<Spy*>(p);s.last_ray=*q;out->hit=1;out->distance=s.hit_distance;
        out->entity=s.obstructed?s.source:s.target;return sdk::Result::success;
    }
};
int main(){
    Spy s;sdk::HostApi host{};sdk::PuppetApi puppet{};sdk::ClipContactApi port{sizeof(port),Spy::bind,Spy::request,Spy::cancel};
    host.context=&s;host.puppet=&puppet;host.clip_contact=&port;host.raycast_solid=Spy::ray;
    sdk::Context c{&host};tap::Port source;
    CHECK(!source.start(c,s.source,s.source));CHECK(!source.start(c,{},s.target));CHECK(source.start(c,s.source,s.target));
    CHECK(!source.start(c,s.source,s.target)&&s.bound==1);
    CHECK(source.update(c,s.target,true,true,false));CHECK(!source.update(c,{},true,true,false));
    CHECK(!source.update(c,s.target,true,false,false));CHECK(!source.update(c,s.target,true,true,true));
    CHECK(!source.update(c,s.target,false,true,false));CHECK(s.requested==1&&s.cancelled==4);
    sdk::EntitySnapshot t{};t.id=s.target;t.fidelity=2;t.region=5;t.position[0]=1;
    sdk::CharacterSnapshot a{};a.ground_state=sdk::CharacterGroundState::grounded;
    auto plan=tap::approach(c,s.source,a,t);CHECK(plan&&!plan->aligned&&plan->gap>.59F&&plan->gap<.62F);
    CHECK(s.last_ray.region==5&&tap::same(s.last_ray.excluded,s.source)&&s.last_ray.direction.x==1&&s.last_ray.direction.z==0);
    a.position[0]=.401;plan=tap::approach(c,s.source,a,t);CHECK(plan&&plan->aligned);
    s.obstructed=true;CHECK(!tap::approach(c,s.source,a,t));s.obstructed=false;
    s.hit_distance=1.19F;CHECK(!tap::approach(c,s.source,a,t));s.hit_distance=.62F;
    t.fidelity=1;CHECK(!tap::approach(c,s.source,a,t));t.fidelity=2;
    a.ground_state=sdk::CharacterGroundState::airborne;CHECK(!tap::approach(c,s.source,a,t));
    tap::Port legacy;host.size=sdk::host_api_v1_puppet_support_extent;CHECK(!legacy.start(c,s.source,s.target));
}
