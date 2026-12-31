#pragma once
#include "vice_bridge.hpp"
#include <cmath>

namespace palmetto {
// Geometry for a fictional game dummy's authored visual calibration, not
// a general mesh-contact model. Explicit reviewed data only, no defaults.
struct InteractionWindow {
    bool reviewed_native_dummy_calibration=false;
    float minimum_forward=0,max_lateral=0,max_heading_error=0;
};
inline bool valid_interaction_window(InteractionWindow w,float radius,float vertical) noexcept {
    return w.reviewed_native_dummy_calibration&&std::isfinite(w.minimum_forward)&&std::isfinite(w.max_lateral)&&
        std::isfinite(w.max_heading_error)&&std::isfinite(radius)&&std::isfinite(vertical)&&
        w.minimum_forward>0&&w.minimum_forward<radius&&w.max_lateral>0&&w.max_lateral<=radius&&
        w.max_heading_error>0&&w.max_heading_error<=1.047198F&&radius<=9&&vertical>0&&vertical<=5;
}
inline bool actual_game_dummy_window(const vice_bridge::sdk::EntitySnapshot& actor,const vice_bridge::sdk::EntitySnapshot& dummy,
    InteractionWindow window,float radius,float vertical,float model_forward_yaw_offset,
    bool visible,bool grounded) noexcept {
    if(!visible||!grounded||!valid_interaction_window(window,radius,vertical)||
       actor.size<sizeof(actor)||dummy.size<sizeof(dummy)||actor.region!=dummy.region||!actor.region||
       actor.fidelity!=2||dummy.fidelity!=2||(actor.flags&5U)!=5U||(dummy.flags&5U)!=5U||
       !vice_bridge::present(actor.id)||!vice_bridge::present(dummy.id)||vice_bridge::equal(actor.id,dummy.id)||
       !std::isfinite(model_forward_yaw_offset))return false;
    for(double p:actor.position)if(!std::isfinite(p))return false;
    for(double p:dummy.position)if(!std::isfinite(p))return false;
    for(float s:actor.scale)if(!std::isfinite(s)||std::abs(s-1)>0.0001F)return false;
    for(float q:actor.rotation)if(!std::isfinite(q))return false;
    const auto* q=actor.rotation;
    const double norm=double(q[0])*q[0]+double(q[1])*q[1]+double(q[2])*q[2]+double(q[3])*q[3];
    // The measured visual source has a unit, upright model root. A camera
    // direction or requested facing is not a readback of the displayed pose.
    if(std::abs(norm-1)>0.001||std::abs(q[0])>.0001||std::abs(q[2])>.0001)return false;
    const double yaw=std::atan2(2.0*q[3]*q[1],1.0-2.0*q[1]*q[1])-model_forward_yaw_offset;
    const double dx=dummy.position[0]-actor.position[0],dz=dummy.position[2]-actor.position[2];
    const double dy=dummy.position[1]-actor.position[1];
    if(!std::isfinite(dx)||!std::isfinite(dz)||!std::isfinite(dy))return false;
    const double forward=std::sin(yaw)*dx+std::cos(yaw)*dz;
    const double lateral=std::cos(yaw)*dx-std::sin(yaw)*dz;
    return forward>=window.minimum_forward&&std::hypot(dx,dz)<=radius&&
        std::abs(lateral)<=window.max_lateral&&std::abs(dy)<vertical&&
        std::abs(std::atan2(lateral,forward))<=window.max_heading_error;
}
// Opt-in gameplay contact tolerance for actual supported world roles (rig40).
// Reuses the finite identity, region, visibility and facing checks, with the
// forgiving full-world arcade band instead of the narrow isolated calibration band.
inline bool actual_arcade_proximity(const vice_bridge::sdk::EntitySnapshot& actor,
        const vice_bridge::sdk::EntitySnapshot& other,float yaw_offset,bool visible,bool grounded) noexcept {
    return actual_game_dummy_window(actor,other,{true,.015F,1.40F,1.047198F},1.40F,.60F,yaw_offset,visible,grounded);
}
} // namespace palmetto
