#include <palmetto/ear_wind.hpp>
#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
#include <limits>
using namespace palmetto::ear_wind;
#define CHECK(x) do{if(!(x))throw std::runtime_error(std::string(__func__)+":"+std::to_string(__LINE__)+" " #x);}while(false)
AirSample air(Exposure e,Vector v){return {true,e!=Exposure::on_foot,true,e,v};}
Motion run(MotionSpring& s,AirSample a,unsigned n){Motion m;while(n--)m=s.step(a,dt);return m;}
void closed(){MotionSpring s;auto m=run(s,air(Exposure::closed_cabin,{0,0,-30}),300);CHECK(m.available&&m.ears[0].bend==0&&m.ears[0].sway==0);}
void open_and_brake(){
    MotionSpring s;const auto low=run(s,air(Exposure::open_top_car,{0,0,-5}),300);
    const auto high=run(s,air(Exposure::open_top_car,{0,0,-30}),300);
    CHECK(low.ears[0].bend>.05F&&high.ears[0].bend>low.ears[0].bend&&high.ears[0].bend<=.62F);
    auto slow=s.step(air(Exposure::closed_cabin,{0,0,-30}),dt);CHECK(slow.ears[0].bend>0&&slow.ears[0].bend<high.ears[0].bend&&high.ears[0].bend-slow.ears[0].bend<.04F);
    auto calm=run(s,air(Exposure::closed_cabin,{0,0,-30}),800);CHECK(calm.available&&calm.ears[0].bend==0&&calm.ears[1].sway==0);
}
void bike_sidewind_reverse(){
    MotionSpring s;auto m=run(s,air(Exposure::motorcycle,{16,0,-22}),360);
    CHECK(m.available&&m.ears[0].bend>.35F&&m.ears[0].sway>.1F);
    auto reversed=run(s,air(Exposure::motorcycle,{-16,0,22}),360);
    CHECK(reversed.ears[0].bend<0&&reversed.ears[0].bend>=-.20F&&reversed.ears[0].sway<-.1F);
}
void deterministic_bounds(){
    MotionSpring a,b;for(unsigned t=0;t<12000;++t){
        const Vector v{std::sin(float(t)*.1F)*25,0,-100*std::abs(std::sin(float(t)*.023F))};
        const auto input=air(t%300<200?Exposure::open_top_car:Exposure::closed_cabin,v);
        auto x=a.step(input,dt),y=b.step(input,dt);
        CHECK(x.available&&y.available);
        for(unsigned i=0;i<2;++i){CHECK(x.ears[i].bend==y.ears[i].bend&&x.ears[i].sway==y.ears[i].sway);
            CHECK(x.ears[i].bend<=.62F&&x.ears[i].bend>=-.2F&&std::abs(x.ears[i].sway)<=.25F);}
    }
}
void invalid_resets(){
    MotionSpring s;auto hot=run(s,air(Exposure::motorcycle,{0,0,-25}),300);CHECK(hot.ears[0].bend>.3F);
    auto missing=air(Exposure::motorcycle,{0,0,-25});missing.available=false;CHECK(!s.step(missing,dt).available);
    auto closed=s.step(air(Exposure::closed_cabin,{}),dt);CHECK(closed.available&&closed.ears[0].bend==0);
    auto wrong=air(Exposure::open_top_car,{0,0,-10});wrong.driver_attached=false;CHECK(!s.step(wrong,dt).available);
    wrong=air(Exposure::on_foot,{0,0,-10});wrong.driver_attached=true;CHECK(!s.step(wrong,dt).available);
    CHECK(!s.step(air(Exposure::unavailable,{}),dt).available&&!s.step(air(Exposure::motorcycle,{}),.1).available);
    CHECK(!s.step(air(Exposure::motorcycle,{0,0,std::numeric_limits<float>::quiet_NaN()}),dt).available);
}
std::array<Node,7> fixture(){return {{{"root",0,-1,false},{"leftA",1,0,false},{"leftB",2,1,false},{"leftAccessory",3,2,false},{"rightA",4,0,false},{"rightB",5,4,false},{"unrelated",6,0,true}}};}
BindingSpec axes(){
    BindingSpec s{};s.reviewed_local_axes=true;
    for(unsigned i=0;i<2;++i){
        s.ears[i].count=2;
        s.ears[i].joints[0]={i?"rightA":"leftA",{1,0,0},{0,0,1},.65F};
        s.ears[i].joints[1]={i?"rightB":"leftB",{1,0,0},{0,0,1},.35F};
    }
    return s;
}
void named_pose_offsets(){
    auto rig=fixture();auto spec=axes();const auto b=resolve(rig,spec);CHECK(b);
    Motion m{true,{{{.4F,.1F},{.2F,-.05F}}}};const auto o=offsets(*b,m);CHECK(o.configured&&o.count==4);
    CHECK(o.offsets[0].node==1&&o.offsets[1].node==2&&o.offsets[2].node==4&&o.offsets[3].node==5);
    for(unsigned i=0;i<o.count;++i){const auto q=o.offsets[i].parent_local_delta;
        CHECK(std::abs(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w-1)<.001F);}
    CHECK(!offsets(*b,{}).configured);
    auto invalid=*b;invalid.ears[1][0].node=invalid.ears[0][0].node;CHECK(!offsets(invalid,m).configured);
    invalid=*b;invalid.ears[0][1].weight=1;CHECK(!offsets(invalid,m).configured);
}
void unsafe_chain_rejected(){
    auto rig=fixture();auto s=axes();s.reviewed_local_axes=false;CHECK(!resolve(rig,s));
    s=axes();s.ears[0].joints[0].name="root";CHECK(!resolve(rig,s));
    s=axes();s.ears[1].joints[0].name="leftA";CHECK(!resolve(rig,s));
    s=axes();s.ears[0].joints[1].weight=.7F;CHECK(!resolve(rig,s));
    s=axes();s.ears[0].joints[1].sway_axis_local={1,0,0};CHECK(!resolve(rig,s));
    s=axes();rig[3].physical_bound=true;CHECK(!resolve(rig,s));rig=fixture();
    rig[2].name="leftA";CHECK(!resolve(rig,s));rig=fixture();rig[2].parent=4;CHECK(!resolve(rig,s));
}
int main(){try{closed();open_and_brake();bike_sidewind_reverse();deterministic_bounds();invalid_resets();named_pose_offsets();unsafe_chain_rejected();
 std::cout<<"7 synthetic ear-wind secondary motion cases passed; no runtime/render/physics\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
