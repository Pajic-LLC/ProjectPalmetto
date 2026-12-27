// Nonblocking, source-qualified near-horizon art overlay. Never modify the installed world.
#include <vice/world/snapshot_file.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
namespace w=vice::world;
using World=w::WorldSnapshot;using Entity=w::SnapshotEntity;using IDs=std::set<std::string>;
static void expect(bool b,const char* m){if(!b)throw std::runtime_error(m);}
static auto bytes(const World&s){auto r=w::encode_world_snapshot(s);expect(bool(r),"world encoding failed");return r.bytes;}
static World read(const char*p){auto r=w::load_world_snapshot(p);expect(r.snapshot.has_value(),"cannot read compiled world");return std::move(*r.snapshot);}
static auto entities(const World&s){std::map<std::string,const Entity*> r;for(auto&e:s.entities)expect(r.emplace(e.persistent_id.to_string(),&e).second,"duplicate entity");return r;}
static IDs resources(const World&s){IDs r;for(auto&e:s.resources)expect(r.insert(e.value.to_string()).second,"duplicate resource");return r;}
static auto binding_index(const World&s){
 std::map<std::string,IDs> x;
 for(auto&e:s.entities){
  std::string mesh,material;
  for(auto&r:e.resource_references){
   if(r.role==w::ResourceRole::render_mesh)mesh=r.resource.value.to_string();
   if(r.role==w::ResourceRole::render_material)material=r.resource.value.to_string();
  }
  if(!mesh.empty()&&!material.empty())x[mesh].insert(material);
 }
 return x;
}
struct Bed {double x,z,rx,rz;};
constexpr Bed approved_beds[]={{10.7,-88.8,3.0,3.2},{33.2,-89.4,7.2,3.0}};
static bool within(w::GlobalPosition p,double pad=0){
 for(auto b:approved_beds){
  double x=(p.x-b.x)/(b.rx+pad),z=(p.z-b.z)/(b.rz+pad);
  if(x*x+z*z<=1.)return true;
 }
 return false;
}
static void check_floor_reserve(const World&before,const World&owner){
 auto prior=entities(before);
 for(auto&e:owner.entities){
  if(!e.spatial_state)continue;
  auto p=e.spatial_state->global_position;
  expect(!within(p),"owner entity/marker occupies a proposed planting footprint");
  auto it=prior.find(e.persistent_id.to_string());
  const bool moved=it==prior.end() || it->second->spatial_state!=e.spatial_state ||
     it->second->authored_transform!=e.authored_transform;
  if(!moved)continue;
  double pad=2.5; // candidate art must not intrude on a nearby new/moved object
  if(e.rigid_box){
    auto extent=e.rigid_box->half_extents;
    auto scale=e.authored_transform ? e.authored_transform->scale : w::AuthoredScale{};
    pad+=std::hypot(double(extent.x)*scale.x,double(extent.z)*scale.z);
  }
  expect(!within(p,pad),"new/moved owner geometry or collider too close to planting reserve");
 }
}
static World compose(const World&before,const World&after,const World&owner){
 auto a=entities(before),b=entities(after),c=entities(owner);auto existing=resources(before),author=resources(after),live=resources(owner);
 auto prior_bindings=binding_index(before),owner_bindings=binding_index(owner);
 IDs added,new_entities,new_rendered,new_colliders;std::vector<w::ResourceId> extra;
 for(auto&r:after.resources)if(!existing.contains(r.value.to_string())){
   expect(!live.contains(r.value.to_string()),"live already contains a proposed new mesh identity");
   added.insert(r.value.to_string());extra.push_back(r);
 }
 expect(added.size()==2,"expected two owned additional landform meshes");
 check_floor_reserve(before,owner);
 World proof=before,output=owner;
 proof.resources.insert(proof.resources.end(),extra.begin(),extra.end());
 output.resources.insert(output.resources.end(),extra.begin(),extra.end());
 size_t rendered=0;
 for(auto&row:after.entities){
   auto id=row.persistent_id.to_string();if(a.contains(id))continue;
   expect(!c.contains(id),"live already contains new entity identity");
   expect(row.spatial_state&&row.authored_transform,"authored placement transform missing");
   Entity pure{};pure.persistent_id=row.persistent_id;pure.spatial_state=row.spatial_state;pure.authored_transform=row.authored_transform;pure.resource_references=row.resource_references;
   std::string mesh,mat,col;
   const auto p=row.spatial_state->global_position;
   for(auto&rr:pure.resource_references){
      auto rid=rr.resource.value.to_string();
      expect(live.contains(rid)||added.contains(rid),"referenced resource absent from the live world");
      if(rr.role==w::ResourceRole::render_mesh){expect(mesh.empty(),"duplicate mesh role");mesh=rid;}
      else if(rr.role==w::ResourceRole::render_material){expect(mat.empty(),"duplicate material role");mat=rid;}
      else if(rr.role==w::ResourceRole::static_collision_mesh){expect(col.empty(),"duplicate collision role");col=rid;}
      else throw std::runtime_error("unexpected added resource role");
   }
   if(!col.empty()){
      expect(mesh.empty()&&mat.empty()&&pure.resource_references.size()==1&&added.contains(col),"unapproved collision shape");
      expect(p.x==0&&p.y==0&&p.z==0,"global earth mesh must share identity-origin placement");
      expect(new_colliders.insert(col).second,"duplicate landscape collider");
   }else{
      expect(!mesh.empty()&&!mat.empty()&&pure.resource_references.size()==2&&live.contains(mat),"only pure rendering");
      ++rendered;
      if(added.contains(mesh)){
        expect(p.x==0&&p.y==0&&p.z==0,"global earth mesh must be at origin");
        expect(new_rendered.insert(mesh).second,"duplicate ground rendering");
      }else{
        expect(within(p),"new plant not constrained to the approved two planting footprints");
        expect(prior_bindings[mesh]==IDs{mat}&&owner_bindings[mesh]==IDs{mat},"live mesh/material binding preimage drifted");
      }
   }
   new_entities.insert(id);proof.entities.push_back(pure);output.entities.push_back(pure);
 }
 expect(new_entities.size()==23&&rendered==21&&new_rendered==added&&new_colliders==added,"unexpected art delta scope");
 expect(bytes(proof)==bytes(after),"authoring delta changed unrelated rows/metadata");
 auto undo=output;
 std::erase_if(undo.entities,[&](auto&e){return new_entities.contains(e.persistent_id.to_string());});
 std::erase_if(undo.resources,[&](auto&r){return added.contains(r.value.to_string());});
 expect(bytes(undo)==bytes(owner),"inverse did not recover the entire owner world");
 return output;
}
#ifndef PALMETTO_OVERLAY_TEST
int main(int argc,char**argv)try{
 expect(argc==5,"usage: near_gap_overlay prior-authored.vworldc candidate-authored.vworldc owner.vworldc fresh-output.vworldc");
 auto result=compose(read(argv[1]),read(argv[2]),read(argv[3]));
 auto data=bytes(result);
 auto*f=std::fopen(argv[4],"wbx");expect(f!=nullptr,"output must be fresh; never clobber owner or source");
 auto n=std::fwrite(data.data(),1,data.size(),f);auto closed=std::fclose(f);
 expect(n==data.size()&&closed==0&&bytes(read(argv[4]))==data,"failed roundtrip; discard staging output");
 std::cout<<"PASS 21 added visual entities + 2 exact terrain colliders, 2 new mesh declarations, inverse original owner bytes exact\n";
 return 0;
}catch(std::exception&e){std::cerr<<"HOLD: "<<e.what()<<"\n";return 2;}
#endif
