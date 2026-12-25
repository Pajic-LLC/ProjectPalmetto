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
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
    bool command_result(const sdk::HostApi* host,radio::Result result) noexcept {
        if(result==radio::Result::ok)return true;
        // Failed metadata/selection is not a change to the prior receiver.
        // Keep its ownership, so later cabin exit or retry still controls it.
        if(result==radio::Result::unavailable||result==radio::Result::invalid_selection||result==radio::Result::invalid_volume||
           (result==radio::Result::not_ready&&controller_->state()==radio::State::ready))return false;
        // Write/host failure: best-effort close while still in writable callback.
        // Never claim silence if mute failed, and do not keep issuing commands.
        const auto closed=controller_->close(host);enabled_=false;
        if(host){sdk::Context c(host);c.log(sdk::LogLevel::warning,closed==radio::Result::ok?
            "Palmetto radio fault: owned output muted; scene replacement required.":"Palmetto radio fault: output silence unconfirmed; scene replacement required.");}
        return false;
    }
#endif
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
        if(enabled_){controller_->cancel_selector();(void)command_result(host,controller_->set_cabin_active(host,false));}
        else if(controller_&&controller_->state()==radio::State::faulted){
            const auto closed=controller_->close(host);
            if(closed!=radio::Result::ok&&host){sdk::Context c(host);c.log(sdk::LogLevel::warning,"Palmetto radio cancellation: output silence unconfirmed.");}
        }
#else
        (void)host;
#endif
    }
    void update(const sdk::HostApi* host,bool mounted,const PadIntent& pad,const KeyboardIntent& keyboard) noexcept {
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
        if(!enabled_)return;
        if(!command_result(host,controller_->set_cabin_active(host,mounted)))return;
        if(!mounted){controller_->cancel_selector();return;}
        if(keyboard.radio_next&&!command_result(host,controller_->next(host)))return;
        if(keyboard.radio_off&&!command_result(host,controller_->tune(host,std::nullopt)))return;
        if(pad.radio_open)(void)controller_->open_selector();
        if(pad.radio_off&&controller_->selector_open())(void)controller_->hover(std::nullopt);
        else if(pad.radio_off&&!command_result(host,controller_->tune(host,std::nullopt)))return;
        else if(controller_->selector_open()&&magnitude(pad.look)>0.4F){
            const auto n=controller_->station_count();
            if(n){constexpr float pi=3.14159265358979323846F;const auto angle=std::atan2(pad.look.z,pad.look.x)+pi;
                const auto sector=std::min(n-1,static_cast<std::size_t>(angle/(2*pi)*n));(void)controller_->hover(sector);}
        }
        if(pad.radio_cancel)controller_->cancel_selector();
        else if(pad.radio_confirm&&controller_->selector_open())(void)command_result(host,controller_->commit_selector(host));
#else
        (void)host;(void)mounted;(void)pad;(void)keyboard;
#endif
    }
    void close_writable(const sdk::HostApi* host) noexcept {
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
        if(controller_&&(controller_->state()==radio::State::ready||controller_->state()==radio::State::faulted)){
            const auto closed=controller_->close(host);
            if(closed!=radio::Result::ok&&host){sdk::Context c(host);c.log(sdk::LogLevel::warning,"Palmetto radio close: output silence unconfirmed.");}
        }
        controller_.reset();
#else
        (void)host;
#endif
        enabled_=false;
    }
    // Actual VICE stop callback is read-only. Do not call control_audio here;
    // writable focus/device/update cancellation owns muting, then the host
    // tears down the scene. Rebuilding a fresh controller needs fresh scene.
    void release_after_stop() noexcept {
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
        controller_.reset();
#endif
        enabled_=false;
    }
};
} // namespace palmetto
