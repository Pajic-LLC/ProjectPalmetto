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
// Read one controller snapshot only in an accepted module update. This
// template checks the actual HostApi layout before touching the optional
// appended callback, and compiles against the earlier header too. The
// packet type is deduced from the genuine SDK callback (never redeclared).
class SharedNativePad final {
    std::uint64_t last_sequence_=0;
    std::uint32_t last_buttons_=0;
    std::optional<vice::runtime::module::GamepadSnapshot> trusted_{};
    bool have_buttons_=false;
    static bool axis(float x,float lo,float hi) noexcept{return std::isfinite(x)&&x>=lo&&x<=hi;}
    static Planar stick(float x,float y) noexcept {
        const auto clamped=limited({x,y},1);
        const auto length=magnitude(clamped);
        if(length<=0.15F)return {};
        const auto scale=(length-0.15F)/(0.85F*length);
        return {clamped.x*scale,clamped.z*scale};
    }
    PadSample unavailable() noexcept {have_buttons_=false;last_buttons_=0;return {};}
    template<class Context,class Result,class HostContext,class Snapshot>
    PadSample read_packet(Context context,Result(*)(HostContext,Snapshot*) noexcept) noexcept {
        Snapshot s{};
        if(context.read_gamepad(s)!=vice::runtime::module::Result::success||
           s.size<sizeof(Snapshot)||!s.sequence)return unavailable();
        if(s.sequence<=last_sequence_)return unavailable();
        const bool gap=last_sequence_&&s.sequence!=last_sequence_+1;
        last_sequence_=s.sequence;
        constexpr std::uint32_t known=(1U<<14U)-1U;
        if(gap||s.connected!=1||s.focused!=1||s.armed!=1||s.reserved||
           ((s.buttons|s.pressed|s.released)&~known)||
           !axis(s.left_x,-1,1)||!axis(s.left_y,-1,1)||!axis(s.right_x,-1,1)||!axis(s.right_y,-1,1)||
           !axis(s.left_trigger,0,1)||!axis(s.right_trigger,0,1))return unavailable();
        if((s.pressed&~s.released&~s.buttons)||(s.released&~s.pressed&s.buttons))return unavailable();
        if(have_buttons_){
            // Real accumulated short tap (neutral -> neutral) is supported.
            // Multiple ambiguous reversals while held, or missing transitions,
            // never invent a release, tune, purchase or action.
            if(((s.buttons&~last_buttons_)&~s.pressed)||((last_buttons_&~s.buttons)&~s.released)||
               (s.pressed&s.released&(last_buttons_|s.buttons))||
               (s.pressed&~s.released&last_buttons_)||(s.released&~s.pressed&~last_buttons_))
                return unavailable();
        }
        have_buttons_=true;last_buttons_=s.buttons;
        const auto held=[&](PadEdge b){return (s.buttons&pad_edge(b))!=0;};
        PadSample p{};p.connected=true;p.a=held(PadEdge::a);p.b=held(PadEdge::b);
        p.y=held(PadEdge::y);p.view=held(PadEdge::view);p.radio_hold=held(PadEdge::radio);
        p.radio_off=held(PadEdge::x);p.use_x_available=true;p.use_x_held=p.radio_off;
        p.lt=s.left_trigger;p.rt=s.right_trigger;p.move=stick(s.left_x,s.left_y);p.look=stick(s.right_x,s.right_y);
        p.observed_edges=true;p.observed_buttons=s.buttons;p.pressed=s.pressed;p.released=s.released;
        // Derive rearm from the actual pre-deadzone raw stick and trigger
        // samples, matching the host's neutral threshold even after a game
        // level missed update. Rescaled small motion must not rearm.
        p.observed_neutral=!s.buttons&&!s.pressed&&!s.released&&
            std::hypot(s.left_x,s.left_y)<=0.15F&&std::hypot(s.right_x,s.right_y)<=0.15F&&
            s.left_trigger<=0.045F&&s.right_trigger<=0.045F;
        return p;
    }
public:
    void reset_session() noexcept {last_sequence_=0;have_buttons_=false;last_buttons_=0;trusted_.reset();}
    [[nodiscard]] const std::optional<vice::runtime::module::GamepadSnapshot>& trusted_snapshot() const noexcept {return trusted_;}
    // If the old SDK lacks the member, this branch is discarded. If a new
    // SDK is compiled but an older host supplies a smaller table, no tail
    // access or read occurs; Context independently checks it again.
    template<class Host,class Context=vice::runtime::module::Context>
    PadSample read(const Host* host) noexcept {
        if constexpr(requires(const Host& h){ h.read_gamepad; }){
            if(!host||host->size<offsetof(Host,read_gamepad)+sizeof(host->read_gamepad)||!host->read_gamepad)
                return unavailable();
            return read_packet(Context(host),host->read_gamepad);
        }else{
            (void)host;return unavailable();
        }
    }
};
struct KeyboardIntent {ContextActions actions{};bool radio_next=false,radio_off=false,use_x_held=false,toggle_lamps=false,handbrake=false,signature_held=false;float throttle=0,steering=0,brake=0;};
class KeyboardRouter {
    using Key=vice::runtime::module::Key;
    std::array<bool,128> held_{};
    bool focused_=true,a_press_=false,a_release_=false,b_press_=false,y_press_=false,view_press_=false,radio_next_=false,radio_off_=false,lamp_press_=false,jog_=false;
    bool down(Key id) const noexcept {const auto index=static_cast<std::size_t>(id);return index<held_.size()&&held_[index];}
public:
    void reset(bool focused=true) noexcept {
        held_.fill(false);focused_=focused;a_press_=a_release_=b_press_=y_press_=view_press_=radio_next_=radio_off_=lamp_press_=false;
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
            case Key::l:if(pressed)lamp_press_=!lamp_press_;break;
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
            if(mounted){out.toggle_lamps=lamp_press_;out.throttle=forward;out.steering=side;out.brake=down(Key::space)?1.0F:0.0F;out.handbrake=down(Key::space);out.radio_next=radio_next_;out.radio_off=radio_off_;}
            else{out.use_x_held=down(Key::x)||radio_off_;out.signature_held=down(Key::k);i.focus_held=down(Key::f);i.a_held=down(Key::space);i.a_pressed=a_press_;i.a_released=a_release_;i.b_pressed=b_press_;i.movement.jog=jog_;i.movement.sprint=down(Key::q);}
        }
        a_press_=a_release_=b_press_=y_press_=view_press_=radio_next_=radio_off_=lamp_press_=false;
        return out;
    }
};
} // namespace palmetto
