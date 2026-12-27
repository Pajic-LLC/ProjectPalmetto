#define PALMETTO_OVERLAY_TEST
#include "gateway_overlay.cpp"
void req(bool b){if(!b)throw std::runtime_error("test assertion");}
template<class F>void rejects(F&&f){bool no=false;try{f();}catch(const std::exception&){no=true;}req(no);}
int main(int argc,char**argv)try{
 req(argc==4);auto a=read(argv[1]),b=read(argv[2]),c=read(argv[3]);
 req(bytes(compose(a,b,a))==bytes(b));
 auto full=compose(a,b,c);req(full.entities.size()==c.entities.size()+11);
 auto owner=c;auto cam=std::find_if(owner.entities.begin(),owner.entities.end(),[](auto&e){return e.camera.has_value();});
 req(cam!=owner.entities.end());cam->spatial_state->global_position.x-=1.;auto id=cam->persistent_id;auto check=compose(a,b,owner);req(get(index(check),id.to_string().c_str()).spatial_state==cam->spatial_state);
 auto moved=c;auto x=std::find_if(moved.entities.begin(),moved.entities.end(),[&](auto&e){return e.persistent_id==id;});
 x->spatial_state->global_position={colliders[0].x,1.,colliders[0].z};rejects([&]{compose(a,b,moved);});
 auto grade_changed=c;auto y=std::find_if(grade_changed.entities.begin(),grade_changed.entities.end(),[](auto&e){return e.persistent_id.to_string()=="05c2583c-614a-53f5-a25b-e41ebe8cc69c";});req(y!=grade_changed.entities.end());y->rigid_box->half_extents.x=.4;
 rejects([&]{compose(a,b,grade_changed);});
 auto lowered=b;auto z=std::find_if(lowered.entities.begin(),lowered.entities.end(),[](auto&e){return e.persistent_id.to_string()==colliders[4].id;});req(z!=lowered.entities.end());z->spatial_state->global_position.y-=.5;
 rejects([&]{compose(a,lowered,c);});
 auto art=b;auto known=index(a);auto foo=std::find_if(art.entities.begin(),art.entities.end(),[&](auto&e){return !known.contains(e.persistent_id.to_string())&&!e.rigid_box;});req(foo!=art.entities.end());for(auto&r:foo->resource_references)if(r.role==w::ResourceRole::render_material){r.resource.value=*w::PersistentId::parse("c0bf208d-2939-5051-86ce-3ae00631acb0");}
 rejects([&]{compose(a,art,c);});
 rejects([&]{compose(a,b,full);});
 auto extra=b;auto vv=std::find_if(extra.entities.begin(),extra.entities.end(),[&](auto&e){return e.persistent_id==id;});vv->spatial_state->global_position.y+=1.;
 rejects([&]{compose(a,extra,c);});
 std::cout<<"PASS nine real source checks: exact compose, independent combined art preserve, owner camera, post occupancy, grade drift, overhead pose drift, material drift, duplicate apply, foreign author edit\n";return 0;
}catch(std::exception&e){std::cerr<<e.what()<<"\n";return 2;}
