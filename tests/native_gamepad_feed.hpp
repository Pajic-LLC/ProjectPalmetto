#pragma once
#include <palmetto/native_input.hpp>
#include <vice/runtime/module_api.hpp>
#include <cstdint>

// Exact shared gamepad SDK test witness, no platform/device or generated
// authoritative input claim. Check all mapped duplicate wire constants.
namespace test_native_pad {
namespace sdk=vice::runtime::module;
using palmetto::pad_edge;using palmetto::PadEdge;
#define CHECK_PAD_BIT(game,engine) static_assert(pad_edge(PadEdge::game)==sdk::gamepad_mask(sdk::GamepadButton::engine))
CHECK_PAD_BIT(a,face_south);CHECK_PAD_BIT(b,face_east);CHECK_PAD_BIT(x,face_west);CHECK_PAD_BIT(y,face_north);
CHECK_PAD_BIT(lights,dpad_up);CHECK_PAD_BIT(radio,dpad_left);CHECK_PAD_BIT(view,view);CHECK_PAD_BIT(l3,left_thumb);CHECK_PAD_BIT(r3,right_thumb);
#undef CHECK_PAD_BIT
struct Feed {
    sdk::GamepadSnapshot sample{};
    unsigned reads=0;
    Feed(){sample.connected=sample.focused=sample.armed=1;}
    void next(std::uint32_t buttons){
        sample.pressed=buttons&~sample.buttons;sample.released=sample.buttons&~buttons;
        sample.buttons=buttons;++sample.sequence;
    }
    void tap(PadEdge b){next(0);sample.pressed=sample.released=pad_edge(b);}
};
template<class Host>
void subscribe(Host& host) {
    host.api.read_gamepad=[](void* context,sdk::GamepadSnapshot* out) noexcept {
        auto& feed=static_cast<Host*>(context)->shared_pad;
        ++feed.reads;*out=feed.sample;return sdk::Result::success;
    };
}
}
