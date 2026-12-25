#pragma once
#include <cstdint>

namespace palmetto {
// One shared contextual X edge, not another physical controller binding.
// Actual host observations supply eligibility and, if multiple are eligible, one
// explicit reviewed focus selection. Never infer reach or execute two actions.
enum class UseTarget : std::uint8_t {none,pickup,vending_purchase,red_roo_drink};
struct UseContext {
    bool active=false,connected=false,window_focused=false,on_foot=false,free=false;
    bool x_held=false,vehicle_requested=false;
    bool pickup_available=false,vending_purchase_available=false,red_roo_drink_available=false;
    UseTarget selected=UseTarget::none;
};
class ContextUseEdge {
    bool armed_=false;
public:
    void cancel() noexcept {armed_=false;}
    [[nodiscard]] UseTarget step(UseContext input) noexcept {
        // Existing Y vehicle action and modal/strike/radio ownership win.
        if(!input.active||!input.connected||!input.window_focused||!input.on_foot||
           !input.free||input.vehicle_requested){cancel();return UseTarget::none;}
        if(!input.x_held){armed_=true;return UseTarget::none;}
        if(!armed_)return UseTarget::none;
        armed_=false; // every press is consumed, even when no valid target
        switch(input.selected){
            case UseTarget::pickup:return input.pickup_available?UseTarget::pickup:UseTarget::none;
            case UseTarget::vending_purchase:return input.vending_purchase_available?UseTarget::vending_purchase:UseTarget::none;
            case UseTarget::red_roo_drink:return input.red_roo_drink_available?UseTarget::red_roo_drink:UseTarget::none;
            case UseTarget::none: {
                const unsigned n=static_cast<unsigned>(input.pickup_available)+
                    static_cast<unsigned>(input.vending_purchase_available)+
                    static_cast<unsigned>(input.red_roo_drink_available);
                if(n!=1)return UseTarget::none;
                if(input.pickup_available)return UseTarget::pickup;
                return input.vending_purchase_available?UseTarget::vending_purchase:UseTarget::red_roo_drink;
            }
        }
        return UseTarget::none;
    }
};
} // namespace palmetto
