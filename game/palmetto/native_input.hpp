#pragma once
#include "context_controls.hpp"
#include <vice/runtime/module_api.hpp>
#include <array>

namespace palmetto {
// Structural connector for the exact external CRASHOUT radio_pad.hpp Pad.
// Xbox mapping is explicitly derived from its observed fields on both native
// platforms: south=A, cancel=B, north=Y, view=Options/Back, hold=D-pad left.
// The provider itself stays external and is not copied or built into this repo.
template<class NativePad> PadSample map_existing_native_pad(const NativePad& p) noexcept {
    PadSample out{};out.connected=p.connected;out.a=p.south;out.b=p.cancel;out.y=p.north;out.view=p.view;
    out.radio_hold=p.hold;out.radio_off=p.off;out.lt=p.lt;out.rt=p.rt;
    out.move={p.move_x,p.move_y};out.look={p.x,p.y};return out;
}
struct KeyboardIntent {ContextActions actions{};bool radio_next=false,radio_off=false,use_x_held=false;float throttle=0,steering=0,brake=0;};
class KeyboardRouter {
    using Key=vice::runtime::module::Key;
    std::array<bool,128> held_{};
    bool focused_=true,a_press_=false,a_release_=false,b_press_=false,y_press_=false,view_press_=false,radio_next_=false,radio_off_=false;
    bool down(Key id) const noexcept {const auto index=static_cast<std::size_t>(id);return index<held_.size()&&held_[index];}
public:
    void reset(bool focused=true) noexcept {
        held_.fill(false);focused_=focused;a_press_=a_release_=b_press_=y_press_=view_press_=radio_next_=radio_off_=false;
    }
    void event(const vice::runtime::module::Event& e) noexcept {
        using EventKind=vice::runtime::module::EventKind;
        if(e.kind==EventKind::window_focus_changed){const bool active=(e.flags&1U)!=0;if(active!=focused_)reset(active);return;}
        if(!focused_||e.kind!=EventKind::key||(e.flags&2U))return;
        const auto index=static_cast<std::size_t>(e.code);if(index>=held_.size())return;
        const bool pressed=(e.flags&1U)!=0;if(held_[index]==pressed)return;held_[index]=pressed;
        switch(static_cast<Key>(e.code)){
            case Key::space:if(pressed)a_press_=true;else a_release_=true;break;
            case Key::b:if(pressed)b_press_=true;break;
            case Key::e:if(pressed)y_press_=true;break;
            case Key::c:if(pressed)view_press_=true;break;
            case Key::r:if(pressed)radio_next_=true;break;
            case Key::x:if(pressed)radio_off_=true;break;
            default:break;
        }
    }
    KeyboardIntent consume(bool mounted,bool active) noexcept {
        KeyboardIntent out{};auto& i=out.actions;i.active=active;i.movement.focused=focused_;
        const float forward=static_cast<float>(down(Key::w)||down(Key::up))-static_cast<float>(down(Key::s)||down(Key::down));
        const float side=static_cast<float>(down(Key::d)||down(Key::right))-static_cast<float>(down(Key::a)||down(Key::left));
        if(focused_&&active){
            i.movement.move=limited({side,forward},1);i.movement.interact_pressed=y_press_;i.movement.camera_pressed=view_press_;
            if(mounted){out.throttle=forward;out.steering=side;out.brake=down(Key::space)?1.0F:0.0F;out.radio_next=radio_next_;out.radio_off=radio_off_;}
            else{out.use_x_held=down(Key::x)||radio_off_;i.focus_held=down(Key::f);i.a_held=down(Key::space);i.a_pressed=a_press_;i.a_released=a_release_;i.b_pressed=b_press_;i.movement.sprint=down(Key::q);}
        }
        a_press_=a_release_=b_press_=y_press_=view_press_=radio_next_=radio_off_=false;
        return out;
    }
};
} // namespace palmetto
