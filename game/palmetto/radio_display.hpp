#pragma once
#include <vice/runtime/module_api.hpp>
#include <array>
#include <optional>
#include <span>
#include <string_view>
#include <cstddef>
#include <cmath>
#include <algorithm>

namespace palmetto {
namespace radio_display {
using Station = std::size_t;
using Selection = std::optional<Station>;
inline constexpr std::size_t max_slots=16;
// A missing slot is an empty wheel segment, NOT the Off command. Default
// empty authored mapping means dense catalogue order for legacy scenes.
struct WheelLayout {
    std::array<Selection,max_slots> slots{};
    std::size_t count=0;bool clockface=false;
    [[nodiscard]] bool configure(std::size_t stations,std::span<const Selection> authored) noexcept {
        *this={};
        if(!stations||stations>max_slots||authored.size()>max_slots)return false;
        std::array<bool,max_slots> seen{};
        if(authored.empty()){
            count=stations;for(Station i=0;i<stations;++i)slots[i]=i;return true;
        }
        for(std::size_t i=0;i<authored.size();++i){
            const auto station=authored[i];
            if(station){if(*station>=stations||seen[*station])return false;seen[*station]=true;}
        }
        for(Station i=0;i<stations;++i)if(!seen[i])return false;
        count=authored.size();clockface=true;std::copy(authored.begin(),authored.end(),slots.begin());return true;
    }
    [[nodiscard]] Selection slot_of(Station station) const noexcept {
        for(std::size_t i=0;i<count;++i)if(slots[i]==station)return i;
        return {};
    }
    [[nodiscard]] Selection aimed_slot(float x,float y,Selection previous={}) const noexcept {
        if(!count||!std::isfinite(x)||!std::isfinite(y))return {};
        constexpr float pi=3.14159265358979323846F;
        if(clockface){
            // Explicit legacy wheel positions: 12 o'clock, clockwise,
            // nearest centre with stable sector hysteresis.
            if(std::hypot(x,y)<0.48F)return {};
            const auto step=2*pi/static_cast<float>(count),angle=std::atan2(x,y);
            if(previous&&*previous<count&&std::abs(std::remainder(angle-step*static_cast<float>(*previous),2*pi))<step*0.59F)return previous;
            const auto sector=static_cast<int>(std::floor(angle/step+0.5F))+static_cast<int>(count);
            return static_cast<std::size_t>(sector%static_cast<int>(count));
        }
        if(std::hypot(x,y)<=0.4F)return {};
        const auto angle=std::atan2(y,x)+pi;
        return std::min(count-1,static_cast<std::size_t>(angle/(2*pi)*count));
    }
};
enum class Hover {closed,off,station,empty};
struct Slot {Selection station{};std::string_view label{};};
struct Track {
    Station station=0;std::string_view label{},title{},creator{};
    vice::runtime::module::AudioProgramSnapshot program{};
    float requested_gain=0;
    std::uint32_t sample_rate=48000;
};
// Synchronous, borrowed string views. A renderer/presenter must copy any data
// it needs beyond the callback. No path, media, logo bytes or sound API.
struct Snapshot {
    bool available=false,cabin_active=false,selector_open=false,output_close_unconfirmed=false;
    std::size_t slot_count=0;
    std::array<Slot,max_slots> slots{};
    Selection tuned{},hovered{},hovered_slot{};
    Hover hover=Hover::closed;
    std::optional<Track> current{},preview{};
};
using Observer=void(*)(const Snapshot&) noexcept;
} // namespace radio_display
} // namespace palmetto
