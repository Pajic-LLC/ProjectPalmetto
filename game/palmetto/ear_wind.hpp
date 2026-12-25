#pragma once
// Game-owned visual secondary motion only. No physics, damage, collision,
// hardware, render command, SDK extension, model asset, or vehicle mutation.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace palmetto::ear_wind {
inline constexpr float pi=3.14159265358979323846F,dt=1.0F/120.0F;
struct Vector {float x=0,y=0,z=0;};
struct Rotation {float x=0,y=0,z=0,w=1;};
inline bool finite(Vector v) noexcept{return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
inline float dot(Vector a,Vector b) noexcept{return a.x*b.x+a.y*b.y+a.z*b.z;}
inline float magnitude(Vector a) noexcept{return std::sqrt(dot(a,a));}
inline bool unit(Vector v) noexcept{return finite(v)&&std::abs(dot(v,v)-1)<.001F;}
inline Rotation axis_angle(Vector axis,float angle) noexcept{
    const float h=angle*.5F,s=std::sin(h);return {axis.x*s,axis.y*s,axis.z*s,std::cos(h)};
}
inline Rotation compose(Rotation a,Rotation b) noexcept {
    return {a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
        a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};
}
enum class Exposure : std::uint8_t {unavailable,closed_cabin,open_top_car,motorcycle,on_foot};
struct AirSample {
    // All facts are supplied by the actual game-owned vehicle/seat, roof and
    // current locomotion observation layer. Not inferred from camera/equipment.
    bool available=false,driver_attached=false,active=false;
    Exposure exposure=Exposure::unavailable;
    Vector model_local_relative_air{}; // +Z model forward; air flow vector, m/s
};
struct Parameters {
    float headwind_reference=24,sidewind_reference=18; // adjustable game feel
    float max_backward=.62F,max_forward=.20F,max_side=.25F;
    float spring_frequency=9,damping_ratio=.85F,max_angular_velocity=3.0F;
    float flutter=.035F,flutter_frequency=4; // small stylized visual sway
};
inline bool valid(Parameters p) noexcept{
    const auto bounded=[](float x,float lo,float hi){return std::isfinite(x)&&x>=lo&&x<=hi;};
    return bounded(p.headwind_reference,1,100)&&bounded(p.sidewind_reference,1,100)&&
       bounded(p.max_backward,0,.9F)&&bounded(p.max_forward,0,.6F)&&bounded(p.max_side,0,.6F)&&
       bounded(p.spring_frequency,1,20)&&bounded(p.damping_ratio,.5F,2)&&bounded(p.max_angular_velocity,.1F,10)&&
       bounded(p.flutter,0,.1F)&&bounded(p.flutter_frequency,0,10);
}
struct EarAngles {float bend=0,sway=0;};
struct Motion {bool available=false;std::array<EarAngles,2> ears{};};
class MotionSpring {
    struct Degree {float angle=0,velocity=0;};
    Parameters p_;
    std::array<Degree,2> bend_{},sway_{};
    float phase_=0;
    static void integrate(Degree& d,float target,float omega,float damping,float max_velocity,float lower,float upper) noexcept{
        const float a=omega*omega*(target-d.angle)-2*damping*omega*d.velocity;
        d.velocity=std::clamp(d.velocity+a*dt,-max_velocity,max_velocity);
        const float candidate=d.angle+d.velocity*dt;
        d.angle=std::clamp(candidate,lower,upper);
        if(candidate!=d.angle)d.velocity=0;
        if(target==0&&std::abs(d.angle)<.00005F&&std::abs(d.velocity)<.0002F)d={};
    }
public:
    explicit MotionSpring(Parameters p={}) noexcept:p_(p){}
    void reset() noexcept{bend_={};sway_={};phase_=0;}
    Motion step(AirSample input,double seconds) noexcept {
        // Unknown, stale, unavailable or malformed input never leaves an old
        // visual offset latched; the future presentation seam must clear it.
        if(!valid(p_)||!input.available||!input.active||!std::isfinite(seconds)||std::abs(seconds-dt)>0.000001||
           !finite(input.model_local_relative_air)||magnitude(input.model_local_relative_air)>120){reset();return {};}
        const auto e=input.exposure;
        if(e==Exposure::unavailable||(!input.driver_attached&&(e==Exposure::closed_cabin||e==Exposure::open_top_car||e==Exposure::motorcycle))||
           (input.driver_attached&&e==Exposure::on_foot)){reset();return {};}
        if(e!=Exposure::closed_cabin&&e!=Exposure::open_top_car&&e!=Exposure::motorcycle&&e!=Exposure::on_foot){reset();return {};}
        const bool exposed=e==Exposure::open_top_car||e==Exposure::motorcycle;
        const auto air=input.model_local_relative_air;
        const float head=exposed?std::clamp(-air.z/p_.headwind_reference,-1.0F,1.0F):0;
        const float side=exposed?std::clamp(air.x/p_.sidewind_reference,-1.0F,1.0F):0;
        const float strength=exposed?std::clamp(std::hypot(air.x,air.z)/p_.headwind_reference,0.0F,1.0F):0;
        if(exposed&&strength>0)phase_=std::fmod(phase_+2*pi*p_.flutter_frequency*(.4F+.6F*strength)*dt,2*pi);
        Motion out{};out.available=true;
        for(unsigned i=0;i<2;++i){
            const float bend_target=head>=0?head*p_.max_backward:head*p_.max_forward;
            const float small_wave=p_.flutter*strength*std::sin(phase_+(i?1.7F:0));
            const float sway_target=std::clamp(side*p_.max_side+small_wave,-p_.max_side,p_.max_side);
            integrate(bend_[i],bend_target,p_.spring_frequency,p_.damping_ratio,p_.max_angular_velocity,-p_.max_forward,p_.max_backward);
            integrate(sway_[i],sway_target,p_.spring_frequency,p_.damping_ratio,p_.max_angular_velocity,-p_.max_side,p_.max_side);
            out.ears[i]={bend_[i].angle,sway_[i].angle};
        }
        return out;
    }
};
// This is metadata only, from an independently verified cooked named-node
// catalog. A glTF source index is not a cooked runtime node index.
struct Node {std::string_view name;std::uint32_t index=0;int parent=-1;bool physical_bound=false;};
struct JointSpec {std::string_view name;Vector bend_axis_local{},sway_axis_local{};float weight=0;};
inline constexpr unsigned max_chain=4,max_offsets=2*max_chain;
struct ChainSpec {std::array<JointSpec,max_chain> joints{};unsigned count=0;};
struct BindingSpec {bool reviewed_local_axes=false;std::array<ChainSpec,2> ears{};};
struct Joint {std::uint32_t node=0;Vector bend{},sway{};float weight=0;};
struct Binding {std::array<std::array<Joint,max_chain>,2> ears{};std::array<unsigned,2> count{};};
struct Offset {std::uint32_t node=0;Rotation parent_local_delta{};};
struct OffsetList {bool configured=false;std::array<Offset,max_offsets> offsets{};unsigned count=0;};
inline std::optional<Binding> resolve(std::span<const Node> catalog,const BindingSpec& spec) noexcept{
    if(!spec.reviewed_local_axes||catalog.empty()||catalog.size()>128)return std::nullopt;
    // Require actual unique ordered cooked node identities.
    for(unsigned i=0;i<catalog.size();++i){
        const auto& n=catalog[i];if(n.name.empty()||n.name.size()>128||n.index!=i||n.parent>=static_cast<int>(i)||n.parent<-1)return std::nullopt;
        for(unsigned j=0;j<i;++j)if(catalog[j].name==n.name)return std::nullopt;
    }
    Binding out{};std::array<bool,128> used{};
    for(unsigned ear=0;ear<2;++ear){
        const auto& chain=spec.ears[ear];if(!chain.count||chain.count>max_chain)return std::nullopt;
        float total=0;
        for(unsigned i=0;i<chain.count;++i){
            const auto& joint=chain.joints[i];if(joint.name.empty()||!unit(joint.bend_axis_local)||!unit(joint.sway_axis_local)||
                std::abs(dot(joint.bend_axis_local,joint.sway_axis_local))>.001F||!std::isfinite(joint.weight)||joint.weight<=0||joint.weight>1)return std::nullopt;
            const auto it=std::find_if(catalog.begin(),catalog.end(),[&](const auto& n){return n.name==joint.name;});
            if(it==catalog.end()||it->parent<0||it->physical_bound||used[it->index])return std::nullopt;
            if(i&&it->parent!=static_cast<int>(out.ears[ear][i-1].node))return std::nullopt;
            // Even a nonphysical ancestor of a physics-bound node may not
            // receive a visual offset. No collision or body pose side-effect.
            for(unsigned n=0;n<catalog.size();++n)if(catalog[n].physical_bound){
                int p=static_cast<int>(n);while(p>=0){if(static_cast<unsigned>(p)==it->index)return std::nullopt;p=catalog[static_cast<unsigned>(p)].parent;}
            }
            used[it->index]=true;total+=joint.weight;
            out.ears[ear][i]={it->index,joint.bend_axis_local,joint.sway_axis_local,joint.weight};
        }
        if(total>1.0001F)return std::nullopt;
        out.count[ear]=chain.count;
    }
    // Do not let both named ear chains be ancestors of each other.
    for(unsigned e=0;e<2;++e)for(unsigned i=0;i<out.count[e];++i){
        int p=catalog[out.ears[e][i].node].parent;
        while(p>=0){
            for(unsigned j=0;j<out.count[1-e];++j)if(out.ears[1-e][j].node==static_cast<std::uint32_t>(p))return std::nullopt;
            p=catalog[static_cast<unsigned>(p)].parent;
        }
    }
    return out;
}
inline OffsetList offsets(const Binding& b,const Motion& m) noexcept{
    if(!m.available)return {};
    OffsetList out{};std::array<bool,128> used{};
    for(unsigned ear=0;ear<2;++ear){
        const auto a=m.ears[ear];if(!std::isfinite(a.bend)||!std::isfinite(a.sway)||std::abs(a.bend)>.91F||std::abs(a.sway)>.61F||!b.count[ear]||b.count[ear]>max_chain)return {};
        float total=0;
        for(unsigned i=0;i<b.count[ear];++i){const auto j=b.ears[ear][i];
            if(!j.node||j.node>=used.size()||used[j.node]||!unit(j.bend)||!unit(j.sway)||std::abs(dot(j.bend,j.sway))>.001F||
               !std::isfinite(j.weight)||j.weight<=0||j.weight>1)return {};
            used[j.node]=true;total+=j.weight;if(total>1.0001F)return {};
            // local_base.rotation * delta. Parent/world recomposition belongs
            // to the generic VICE presentation seam, not game physics.
            out.offsets[out.count++]={j.node,compose(axis_angle(j.bend,a.bend*j.weight),axis_angle(j.sway,a.sway*j.weight))};
        }
    }
    out.configured=true;return out;
}
} // namespace palmetto::ear_wind
