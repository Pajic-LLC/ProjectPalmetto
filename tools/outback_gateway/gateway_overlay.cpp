// Optional Stage12 gateway composition, exact authored scope only.
#include <vice/world/snapshot_file.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
namespace w=vice::world;using World=w::WorldSnapshot;using Entity=w::SnapshotEntity;using IDs=std::set<std::string>;
static void expect(bool b,const char*m){if(!b)throw std::runtime_error(m);}
static auto bytes(const World&s){auto r=w::encode_world_snapshot(s);expect(bool(r),"world encode");return r.bytes;}
static World read(const char*p){auto r=w::load_world_snapshot(p);expect(r.snapshot.has_value(),"world decode");return std::move(*r.snapshot);}
static auto index(const World&s){std::map<std::string,const Entity*> r;for(auto&e:s.entities)expect(r.emplace(e.persistent_id.to_string(),&e).second,"duplicate entity");return r;}
static auto rs(const World&s){IDs r;for(auto&e:s.resources)expect(r.insert(e.value.to_string()).second,"duplicate resource");return r;}
static bool near(double a,double b,double eps=1e-4){return std::abs(a-b)<eps;}
struct Shape {const char* id;double x,y,z,sx,sy,sz;};
constexpr Shape colliders[]={
 {"af0ed687-bd4f-5261-9818-8b62d333ec81",-19.9291133,1.918,-64.2093915,.76,3.83,.76},
 {"b13501fa-342b-51d8-b7bd-56b10c83c386",-22.4947322,1.918,-70.5068196,.76,3.83,.76},
 {"b8c8432d-e041-556e-ba05-cf281b12f1a4",-21.665708,3.997,-67.1732301,7.45,.335,.24},
 {"ed4f2905-0622-52c2-94ff-4acf2ef7a06e",-20.7581375,3.997,-67.542981,7.45,.335,.24},
 {"04ad12fc-4868-50cf-9d4a-a1abd587a7e5",-21.8981572,3.768,-67.0785286,3.3,1.059,.105}};
const std::map<std::string,std::string> allowed={
 {"f34f8547-71a1-5fc9-8db0-6e260c6be796","d2658004-6aa0-591e-bedb-1be344eeb4cc"},
 {"eacd8f5a-b497-5f04-b088-bfcfc8441618","82829d8d-15dd-5d14-9338-8a20b2c2a480"},
 {"d250864d-be34-5803-8e97-d7632299e5e9","857007c3-652e-5f48-9f8d-e89b518af6f7"},
 {"e6f3d063-6294-5d68-a905-611cacd1e75c","9439717b-01f9-5aa4-b40e-0a54daf2f300"},
 {"bf92f190-e55f-5904-a22a-43153f08518d","3f219261-26e8-5326-af3a-5910d3972a5f"},
 {"a041e34d-b18b-5f59-b549-7bee9a6277b1","14bb890b-a6a0-51bb-b356-91f6cc9450f4"}};
static const Entity& get(const auto&m,const char*id){auto it=m.find(id);expect(it!=m.end(),"missing authored terrain row");return *it->second;}
static void grade(const World&before,const World&owner){
 auto a=index(before),b=index(owner);
 for(auto id:{"05c2583c-614a-53f5-a25b-e41ebe8cc69c","45fa5cb6-653a-57da-82d3-047c29e9fac0"}){
  auto& x=get(a,id);auto& y=get(b,id);
  expect(x.spatial_state==y.spatial_state&&x.authored_transform==y.authored_transform&&x.resource_references==y.resource_references,"authored grade render/physics preimage drifted");
  if(x.rigid_box){
   expect(y.rigid_box.has_value(),"grade collider removed");
   auto q=*y.rigid_box, p=*x.rigid_box;
   expect(q.motion==w::RigidMotion::static_body&&q.half_extents.x==p.half_extents.x&&q.half_extents.y==p.half_extents.y&&q.half_extents.z==p.half_extents.z&&q.continuous==p.continuous&&q.trigger==p.trigger,"grade collider dimensions/state drifted");
  }else expect(!y.rigid_box,"unexpected rendered-grade body");
 }
}
static bool close_to_support(w::GlobalPosition p,double pad){
 return std::min(std::hypot(p.x-colliders[0].x,p.z-colliders[0].z),std::hypot(p.x-colliders[1].x,p.z-colliders[1].z))<=pad;
}
static void reserve(const World&before,const World&owner){
 auto orig=index(before);
 for(auto&e:owner.entities){
  if(!e.spatial_state)continue;
  auto p=e.spatial_state->global_position;
  expect(!close_to_support(p,.62),"existing owner entity center occupies a post footing");
  auto it=orig.find(e.persistent_id.to_string());
  if(it!=orig.end()&&e.spatial_state==it->second->spatial_state&&e.authored_transform==it->second->authored_transform)continue;
  double rad=.75,top=p.y;
  if(e.rigid_box){
   auto scale=e.authored_transform?e.authored_transform->scale:w::AuthoredScale{};
   auto extent=e.rigid_box->half_extents;
   rad+=std::hypot(double(extent.x)*scale.x,double(extent.z)*scale.z);
   top+=extent.y*scale.y;
  }
  expect(!close_to_support(p,rad),"new or moved owner geometry near structural support");
  if(e.rigid_box && top>3.15)
    expect(std::hypot(p.x+21.2119228,p.z+67.3581055)>3.95+rad,"new tall collider overlaps shade structure");
  // An actual new/moved static visual mesh very near the gateway must be
  // reviewed rather than assuming its height. Passing animated actors may
  // remain beneath the published 3.24m headroom.
  const bool static_visual=!e.rig_part&&!e.character_attachment&&!e.character&&!e.vehicle&&std::ranges::any_of(e.resource_references,[](auto&r){return r.role==w::ResourceRole::render_mesh;});
  if(static_visual)expect(std::hypot(p.x+21.2119228,p.z+67.3581055)>4.2,"new or moved owner static visual too close to proposed gateway");
 }
}
static void pose(const Entity&e,double x,double y,double z,double sx,double sy,double sz){
 expect(e.spatial_state&&e.authored_transform,"missing gate pose");
 auto p=e.spatial_state->global_position;auto t=*e.authored_transform;auto q=t.rotation;auto sc=t.scale;
 expect(near(p.x,x)&&near(p.y,y)&&near(p.z,z)&&near(sc.x,sx)&&near(sc.y,sy)&&near(sc.z,sz)&&near(q.x,0)&&near(q.y,.829848446)&&near(q.z,0)&&near(q.w,.55798885),"gate pose does not match qualified authoring");
}
static World compose(const World&before,const World&after,const World&owner){
 auto old=index(before),live=index(owner);auto orr=rs(before),lr=rs(owner);IDs added,used,new_ids,collider_ids;std::vector<w::ResourceId> new_resources;
 grade(before,owner);reserve(before,owner);
 for(auto&r:after.resources)if(!orr.contains(r.value.to_string())){
  auto id=r.value.to_string();expect(allowed.contains(id)&&!lr.contains(id),"unexpected or occupied gateway mesh identity");added.insert(id);new_resources.push_back(r);
 }
 expect(added.size()==6,"requires six exact new render mesh declarations");
 World proof=before,out=owner;proof.resources.insert(proof.resources.end(),new_resources.begin(),new_resources.end());out.resources.insert(out.resources.end(),new_resources.begin(),new_resources.end());
 for(auto&e:after.entities){
  auto id=e.persistent_id.to_string();if(old.contains(id))continue;
  expect(!live.contains(id),"owner already contains gateway entity");
  Entity pure{};pure.persistent_id=e.persistent_id;pure.spatial_state=e.spatial_state;pure.authored_transform=e.authored_transform;pure.resource_references=e.resource_references;
  if(e.rigid_box){
   auto it=std::find_if(std::begin(colliders),std::end(colliders),[&](auto&s){return id==s.id;});
   expect(it!=std::end(colliders)&&e.resource_references.empty(),"unexpected gateway collision shape");pose(e,it->x,it->y,it->z,it->sx,it->sy,it->sz);
   auto q=*e.rigid_box;expect(q.motion==w::RigidMotion::static_body&&near(q.half_extents.x,.5)&&near(q.half_extents.y,.5)&&near(q.half_extents.z,.5)&&!q.trigger&&!q.continuous,"unapproved structural collider");
   pure.rigid_box=e.rigid_box;collider_ids.insert(id);
  }else{
   pose(e,-21.2119228,.002,-67.3581055,1,1,1);
   expect(e.resource_references.size()==2,"new ornamental object must be pure render");
   std::string mesh,mat;
   for(auto&r:pure.resource_references){
    if(r.role==w::ResourceRole::render_mesh)mesh=r.resource.value.to_string();
    else if(r.role==w::ResourceRole::render_material)mat=r.resource.value.to_string();
    else throw std::runtime_error("unexpected gateway resource role");
   }
   expect(added.contains(mesh)&&allowed.at(mesh)==mat&&lr.contains(mat)&&used.insert(mesh).second,"unapproved gateway mesh/material binding");
  }
  new_ids.insert(id);proof.entities.push_back(pure);out.entities.push_back(pure);
 }
 expect(new_ids.size()==11&&used==added&&collider_ids.size()==5,"six render entities and five precise static colliders");
 expect(bytes(proof)==bytes(after),"authoring delta includes unrelated edits");
 auto inverse=out;
 std::erase_if(inverse.entities,[&](auto&e){return new_ids.contains(e.persistent_id.to_string());});
 std::erase_if(inverse.resources,[&](auto&r){return added.contains(r.value.to_string());});
 expect(bytes(inverse)==bytes(owner),"owner inverse not exact");
 return out;
}
#ifndef PALMETTO_OVERLAY_TEST
int main(int n,char**v)try{expect(n==5,"usage: gateway_overlay BEFORE AFTER OWNER_COPY ABSENT_OUTPUT");
 auto out=compose(read(v[1]),read(v[2]),read(v[3]));auto d=bytes(out);
 auto*f=std::fopen(v[4],"wbx");expect(f!=nullptr,"exclusive absent-output creation failed");auto k=std::fwrite(d.data(),1,d.size(),f);auto c=std::fclose(f);
 expect(k==d.size()&&c==0&&bytes(read(v[4]))==d,"world roundtrip failed; discard isolated staging");
 std::cout<<"PASS exact six gateway renders, five approved structural colliders, unchanged grade/owner and byte-exact inverse\n";
 return 0;
}catch(std::exception&e){std::cerr<<"HOLD "<<e.what()<<"\n";return 2;}
#endif
