// Optional Stage10 ground-cover composition. Three new render-only assets, no owner edits.
#include <vice/world/snapshot_file.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
namespace w=vice::world;
using World=w::WorldSnapshot;using Entity=w::SnapshotEntity;using IDs=std::set<std::string>;
static void expect(bool x,const char*m){if(!x)throw std::runtime_error(m);}
static auto bytes(const World&s){auto r=w::encode_world_snapshot(s);expect(bool(r),"world encode failed");return r.bytes;}
static World load(const char*p){auto r=w::load_world_snapshot(p);expect(r.snapshot.has_value(),"world decode failed");return std::move(*r.snapshot);}
static auto index(const World&s){std::map<std::string,const Entity*> r;for(const auto&e:s.entities)expect(r.emplace(e.persistent_id.to_string(),&e).second,"duplicate entity identity");return r;}
static IDs resources(const World&s){IDs r;for(const auto&e:s.resources)expect(r.insert(e.value.to_string()).second,"duplicate resource identity");return r;}
struct Bed {const char*render;const char*collision;const char*mesh;double x,z,rx,rz;};
constexpr Bed beds[]={
 {"7c1ab81e-4700-5be5-a5c3-baa85c1db6a4","058265eb-a647-5673-8d69-b84802d57adb","70944cd3-f136-50b5-9b5e-2bf4a06bc3e1",-34.9,-50.8,3.1,1.85},
 {"c0877cc0-8bd1-53db-a0c4-0dc4e7612ac3","e9e0d622-1eaf-5769-9a35-143e1c3201fd","2983bc2d-a90e-5a87-ae15-04cff7962979",-40.3,-64.8,3.5,1.95},
 {"bdae665c-6e5a-56f6-b62e-9183ffe4a2ff","87abae23-73d1-596d-bb43-1174e7c63aa6","854e42f9-2ece-54e2-9041-0b689d2235b2",-26.8,-50.7,4.2,2.55},
 {"21613719-822b-5eba-a1a1-5a914b56d2b8","239d554f-a7eb-521d-84b2-d9d099e69121","ee59f315-ef6a-514f-8858-ede62b03deb9",-26.0,-71.8,3.15,1.7}};
const std::map<std::string,std::string> allowed_mesh_material={
 {"d30ca417-dbed-5ffb-aa7b-64309cd74abd","6999c381-6260-57f3-b396-df0bdb5acdfb"},
 {"80dfffb0-a4d0-5596-8c62-b6258fc23682","490d61d6-a5bc-5138-aaf5-4aec60318658"},
 {"129bc10d-8636-5d70-9387-43c05d1b204c","857007c3-652e-5f48-9f8d-e89b518af6f7"}};
static bool within(w::GlobalPosition p,double pad=0.){
 for(auto b:beds){double x=(p.x-b.x)/(b.rx+pad), z=(p.z-b.z)/(b.rz+pad);if(x*x+z*z<=1.)return true;}return false;
}
static const Entity& need(const std::map<std::string,const Entity*>& m,const char* id){
 auto it=m.find(id);expect(it!=m.end(),"missing actual substrate entity");return *it->second;
}
static void substrate(const World&prior,const World&owner){
 auto a=index(prior),b=index(owner);
 for(auto bed:beds){
  for(auto id:{bed.render,bed.collision}){
   auto& origin=need(a,id);auto& live=need(b,id);
   expect(origin.spatial_state==live.spatial_state&&origin.authored_transform==live.authored_transform,"bed position or scale drifted");
   expect(origin.spatial_state&&origin.authored_transform,"bed missing authored placement");
   auto p=origin.spatial_state->global_position;
   expect(std::abs(p.x-bed.x)<1e-5&&std::abs(p.z-bed.z)<1e-5&&std::abs(p.y)<1e-5,"unexpected bed origin");
   auto role=(id==bed.render?w::ResourceRole::render_mesh:w::ResourceRole::static_collision_mesh);
   bool match=false;
   for(auto&ref:live.resource_references)
     if(ref.role==role&&ref.resource.value.to_string()==bed.mesh)match=true;
   expect(match,"bed mesh/physics reference drifted");
   expect(origin.resource_references==live.resource_references,"bed material or resource bindings changed");
  }
 }
 for(auto& e:owner.entities){
  if(!e.spatial_state)continue;
  auto p=e.spatial_state->global_position;
  auto it=a.find(e.persistent_id.to_string());
  if(it!=a.end()&&e.spatial_state==it->second->spatial_state&&e.authored_transform==it->second->authored_transform)continue;
  double pad=0.;
  if(e.rigid_box){
   auto extent=e.rigid_box->half_extents;
   auto scale=e.authored_transform?e.authored_transform->scale:w::AuthoredScale{};
   pad=std::hypot(double(extent.x)*scale.x,double(extent.z)*scale.z);
  }
  expect(!within(p,pad),"new or moved owner entity overlaps the planted beds");
 }
}
static World compose(const World&prior,const World&authored,const World&owner){
 auto old=index(prior),current=index(owner);auto old_res=resources(prior),live_res=resources(owner);
 IDs newmesh,newrows,used;std::vector<w::ResourceId> additions;
 substrate(prior,owner);
 for(auto&r:authored.resources)if(!old_res.contains(r.value.to_string())){
  auto id=r.value.to_string();
  expect(allowed_mesh_material.contains(id)&&!live_res.contains(id),"unknown or occupied new ground detail mesh");
  newmesh.insert(id);additions.push_back(r);
 }
 expect(newmesh.size()==3,"expected three new batch mesh resources");
 World verify=prior,out=owner;
 verify.resources.insert(verify.resources.end(),additions.begin(),additions.end());
 out.resources.insert(out.resources.end(),additions.begin(),additions.end());
 for(auto&e:authored.entities){
  auto id=e.persistent_id.to_string();if(old.contains(id))continue;
  expect(!current.contains(id),"new render entity already exists in owner");
  expect(e.spatial_state&&e.authored_transform&&e.resource_references.size()==2,"not an exact render-only placement");
  Entity visual{};visual.persistent_id=e.persistent_id;visual.spatial_state=e.spatial_state;visual.authored_transform=e.authored_transform;visual.resource_references=e.resource_references;
  auto p=e.spatial_state->global_position;expect(p.x==0&&p.y==0&&p.z==0,"global batch mesh must be at origin");
  std::string mesh,mat;
  for(auto&rr:visual.resource_references){
   if(rr.role==w::ResourceRole::render_mesh){expect(mesh.empty(),"duplicate mesh role");mesh=rr.resource.value.to_string();}
   else if(rr.role==w::ResourceRole::render_material){expect(mat.empty(),"duplicate material role");mat=rr.resource.value.to_string();}
   else throw std::runtime_error("unexpected additional role");
  }
  expect(newmesh.contains(mesh)&&allowed_mesh_material.at(mesh)==mat&&live_res.contains(mat),"exact admitted detail-material binding missing");
  expect(used.insert(mesh).second,"duplicate rendered batch");newrows.insert(id);
  verify.entities.push_back(visual);out.entities.push_back(visual);
 }
 expect(newrows.size()==3&&used==newmesh,"expect three pure visual entities");
 expect(bytes(verify)==bytes(authored),"source delta altered unrelated rows/metadata");
 auto inverse=out;
 std::erase_if(inverse.entities,[&](auto&e){return newrows.contains(e.persistent_id.to_string());});
 std::erase_if(inverse.resources,[&](auto&r){return newmesh.contains(r.value.to_string());});
 expect(bytes(inverse)==bytes(owner),"inverse must recover owner byte-for-byte");
 return out;
}
#ifndef PALMETTO_OVERLAY_TEST
int main(int argc,char**argv)try{
 expect(argc==5,"usage: stage10_overlay prior.vworldc candidate.vworldc owner.vworldc absent-output.vworldc");
 auto a=compose(load(argv[1]),load(argv[2]),load(argv[3]));auto d=bytes(a);
 auto*f=std::fopen(argv[4],"wbx");expect(f!=nullptr,"output already exists or unavailable");
 auto n=std::fwrite(d.data(),1,d.size(),f);auto close=std::fclose(f);
 expect(n==d.size()&&close==0&&bytes(load(argv[4]))==d,"write/readback failed; discard staging result");
 std::cout<<"PASS three render-only detail batches, exact four bed render/collision preimages, all owner rows recovered by inverse\n";return 0;
}catch(std::exception&e){std::cerr<<"HOLD "<<e.what()<<"\n";return 2;}
#endif
