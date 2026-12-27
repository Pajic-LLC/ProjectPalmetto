#define PALMETTO_OVERLAY_TEST
#include "near_gap_overlay.cpp"
#include <cassert>
static void require(bool b){if(!b)throw std::runtime_error("test assertion");}
template<class F>static void rejects(F&&f){bool no=false;try{f();}catch(const std::exception&){no=true;}require(no);}
int main(int n,char**v)try{
 require(n==3);auto a=read(v[1]),b=read(v[2]);
 auto old=compose(a,b,a);require(bytes(old)==bytes(b));
 // Preserve an unrelated live camera adjustment rather than copying authored world wholesale.
 auto live=a;auto it=std::find_if(live.entities.begin(),live.entities.end(),[](auto&e){return e.camera.has_value();});
 require(it!=live.entities.end()&&it->spatial_state);it->spatial_state->global_position.x-=1.;
 auto actual=compose(a,b,live);auto id=it->persistent_id;auto got=std::find_if(actual.entities.begin(),actual.entities.end(),[&](auto&e){return e.persistent_id==id;});
 require(got->spatial_state==it->spatial_state);
 // Foreign author edit must be rejected (can't smuggle it alongside terrain).
 auto drift=b;auto camera=std::find_if(drift.entities.begin(),drift.entities.end(),[&](auto&e){return e.persistent_id==id;});camera->spatial_state->global_position.x+=1.;
 rejects([&]{compose(a,drift,a);});
 // Live already contains proposed IDs: no double apply.
 rejects([&]{compose(a,b,b);});
 // Owner has moved a real marker/camera into a proposed island.
 auto occupied=live;std::find_if(occupied.entities.begin(),occupied.entities.end(),[&](auto&e){return e.persistent_id==id;})->spatial_state->global_position={10.7,1, -88.8};
 rejects([&]{compose(a,b,occupied);});
 // Owner moved a marker into the buffered area outside exact soil.
 std::find_if(occupied.entities.begin(),occupied.entities.end(),[&](auto&e){return e.persistent_id==id;})->spatial_state->global_position={10.7,1,-93.5};
 rejects([&]{compose(a,b,occupied);});
 // Lost live texture/material binding changes should stop instead of resurrecting stale art.
 auto bad=a;auto known=entities(a);std::string mesh,material;
 for(auto&e:b.entities){
   if(known.contains(e.persistent_id.to_string())||!e.spatial_state||!within(e.spatial_state->global_position))continue;
   for(auto&r:e.resource_references){if(r.role==w::ResourceRole::render_mesh)mesh=r.resource.value.to_string();if(r.role==w::ResourceRole::render_material)material=r.resource.value.to_string();}
   if(!mesh.empty()&&!material.empty())break;
 }
 require(!mesh.empty()&&!material.empty());std::string replacement;
 for(auto&e:bad.entities)for(auto&r:e.resource_references)if(r.role==w::ResourceRole::render_material&&r.resource.value.to_string()!=material)replacement=r.resource.value.to_string();
 require(!replacement.empty());
 for(auto&e:bad.entities)if(std::ranges::any_of(e.resource_references,[&](auto&r){return r.role==w::ResourceRole::render_mesh&&r.resource.value.to_string()==mesh;}))
   for(auto&r:e.resource_references)if(r.role==w::ResourceRole::render_material)r.resource.value=*w::PersistentId::parse(replacement);
 rejects([&]{compose(a,b,bad);});
 std::cout<<"PASS 7 real private reference tests: exact composition, owner camera retained, author drift, repeated application, occupied and buffered footprint, live binding drift.\n";
 return 0;
}catch(std::exception&e){std::cerr<<e.what()<<"\n";return 2;}
