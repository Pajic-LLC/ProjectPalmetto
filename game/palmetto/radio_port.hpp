#pragma once
#include "scene_roles.hpp"
#include "native_input.hpp"
#include <memory>
#include <string>
#include <vector>

#if __has_include("radio.hpp")
#include "radio.hpp"
#define PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE 1
#else
#define PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE 0
#endif
namespace palmetto {
class RadioPort {
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
    std::unique_ptr<radio::Controller> controller_;
#endif
    bool enabled_=false;
public:
    bool start(const sdk::HostApi* host,const SceneSpec& scene,const SceneRoles& roles) {
        if(scene.own_radio.empty())return true; // neutral fixture has no audio; never fake availability
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
        if(!scene.existing_radio_probe.empty())return false; // do not adopt or collide with prior receiver
        std::vector<radio::Station> catalog;
        const auto reserved=[&](sdk::EntityId id){
            for(auto r:{roles.project,roles.environment,roles.spawn,roles.actor,roles.camera,roles.vehicle})if(vice_bridge::equal(id,r))return true;
            for(auto r:roles.npcs)if(vice_bridge::equal(id,r))return true;
            return false;
        };
        for(const auto& station:scene.own_radio){
            auto id=parse_uuid(station.output);if(!id||reserved(*id))return false;
            radio::Station s{*id,std::string(station.label),{},station.initial_phase};
            for(const auto& cue:station.cues){auto cid=parse_uuid(cue.entity);if(!cid||reserved(*cid))return false;s.cues.push_back({*cid,std::string(cue.title),std::string(cue.creator)});}
            catalog.push_back(std::move(s));
        }
        controller_=std::make_unique<radio::Controller>(std::move(catalog));
        enabled_=controller_->start(host)==radio::Result::ok;
        return enabled_;
#else
        (void)host;(void)roles;return false;
#endif
    }
    bool enabled() const noexcept {return enabled_;}
    void cancel(const sdk::HostApi* host) noexcept {
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
        if(enabled_){controller_->cancel_selector();if(controller_->set_cabin_active(host,false)!=radio::Result::ok)enabled_=false;}
#else
        (void)host;
#endif
    }
    void update(const sdk::HostApi* host,bool mounted,const PadIntent& pad,const KeyboardIntent& keyboard) noexcept {
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
        if(!enabled_)return;
        if(controller_->set_cabin_active(host,mounted)!=radio::Result::ok){enabled_=false;return;}
        if(!mounted){controller_->cancel_selector();return;}
        if(keyboard.radio_next&&controller_->next(host)!=radio::Result::ok){enabled_=false;return;}
        if(keyboard.radio_off&&controller_->tune(host,std::nullopt)!=radio::Result::ok){enabled_=false;return;}
        if(pad.radio_open)(void)controller_->open_selector();
        if(pad.radio_off&&controller_->selector_open())(void)controller_->hover(std::nullopt);
        else if(controller_->selector_open()&&magnitude(pad.look)>0.4F){
            const auto n=controller_->station_count();
            if(n){constexpr float pi=3.14159265358979323846F;const auto angle=std::atan2(pad.look.z,pad.look.x)+pi;
                const auto sector=std::min(n-1,static_cast<std::size_t>(angle/(2*pi)*n));(void)controller_->hover(sector);}
        }
        if(pad.radio_cancel)controller_->cancel_selector();
        else if(pad.radio_confirm&&controller_->selector_open()&&controller_->commit_selector(host)!=radio::Result::ok)enabled_=false;
#else
        (void)host;(void)mounted;(void)pad;(void)keyboard;
#endif
    }
    void stop(const sdk::HostApi* host) noexcept {
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
        if(controller_){(void)controller_->close(host);}
        controller_.reset();
#else
        (void)host;
#endif
        enabled_=false;
    }
};
} // namespace palmetto
