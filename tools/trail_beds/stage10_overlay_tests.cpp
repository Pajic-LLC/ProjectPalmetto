#define PALMETTO_OVERLAY_TEST
#include "stage10_overlay.cpp"
static void req(bool b){if(!b)throw std::runtime_error("test assertion");}
template<class F>static void rejects(F&&f){bool no=false;try{f();}catch(const std::exception&){no=true;}req(no);}
int main(int argc,char**argv)try{
 req(argc==4);auto a=load(argv[1]),b=load(argv[2]),c=load(argv[3]);
 req(bytes(compose(a,b,a))==bytes(b));auto both=compose(a,b,c);req(both.entities.size()==c.entities.size()+3);
 auto owner=c;auto cam=std::find_if(owner.entities.begin(),owner.entities.end(),[](auto&e){return e.camera.has_value();});req(cam!=owner.entities.end());auto cid=cam->persistent_id;cam->spatial_state->global_position.x-=2.;
 auto actual=compose(a,b,owner);auto moved=std::find_if(actual.entities.begin(),actual.entities.end(),[&](auto&e){return e.persistent_id==cid;});
 req(moved->spatial_state==cam->spatial_state);
 auto bed=std::find_if(owner.entities.begin(),owner.entities.end(),[](auto&e){return e.persistent_id.to_string()==beds[0].render;});req(bed!=owner.entities.end());bed->spatial_state->global_position.x+=.001;
 rejects([&]{compose(a,b,owner);});
 auto changed=c;auto col=std::find_if(changed.entities.begin(),changed.entities.end(),[](auto&e){return e.persistent_id.to_string()==beds[1].collision;});req(col!=changed.entities.end());col->resource_references.front().resource.value=*w::PersistentId::parse(beds[2].mesh);
 rejects([&]{compose(a,b,changed);});
 changed=c;auto active=std::find_if(changed.entities.begin(),changed.entities.end(),[&](auto&e){return e.persistent_id==cid;});active->spatial_state->global_position={beds[0].x,1,beds[0].z};
 rejects([&]{compose(a,b,changed);});
 rejects([&]{compose(a,b,both);});
 auto foreign=b;auto auth=std::find_if(foreign.entities.begin(),foreign.entities.end(),[&](auto&e){return e.persistent_id==cid;});auth->spatial_state->global_position.z+=1.;
 rejects([&]{compose(a,foreign,c);});
 std::cout<<"PASS 8 actual reference checks; exact compose, independent near overlay composition, owner camera preserved, bed/physics drift, owner overlap, repeat apply, unrelated author drift refused\n";
 return 0;
}catch(std::exception&e){std::cerr<<e.what()<<"\n";return 2;}
