#pragma once
#include "scene_roles.hpp"
#include "native_input.hpp"
#include <memory>
#include <string>
#include <vector>

#if __has_include("radio.hpp")
#include "radio.hpp"
#include "local_radio_session.hpp"
#define PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE 1
#else
#define PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE 0
#endif
namespace palmetto {
class RadioPort {
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
    std::unique_ptr<radio::Controller> controller_;
    std::unique_ptr<radio::LocalSession> local_;
#endif
    bool enabled_=false,close_unconfirmed_=false;
    radio_display::WheelLayout wheel_{};
    radio_display::Observer observer_=nullptr;
    radio_display::Selection aimed_slot_{},last_sector_{};
    bool empty_hover_=false;
    void clear_aim() noexcept {aimed_slot_.reset();last_sector_.reset();empty_hover_=false;}
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
    template<class Receiver>
    void fill_snapshot(const sdk::HostApi* host,const Receiver& receiver,radio_display::Snapshot& out) const noexcept {
        if(!enabled_||!receiver.accepts_host(host))return;
        out.available=true;out.cabin_active=receiver.cabin_active();
        out.selector_open=receiver.selector_open();out.slot_count=wheel_.count;
        for(std::size_t i=0;i<wheel_.count;++i){
            out.slots[i].station=wheel_.slots[i];
            if(wheel_.slots[i])out.slots[i].label=receiver.station_label(*wheel_.slots[i]);
        }
        out.tuned=receiver.tuned();
        const auto track=[](const radio::NowPlaying& item){return radio_display::Track{
            item.station,item.station_label,item.title,item.creator,item.program,item.requested_gain,item.sample_rate};};
        if(const auto current=receiver.current(host))out.current=track(*current);
        if(out.selector_open){
            out.hovered_slot=aimed_slot_;
            if(empty_hover_)out.hover=radio_display::Hover::empty;
            else{
                out.hovered=receiver.hovered();
                out.hover=out.hovered?radio_display::Hover::station:radio_display::Hover::off;
                if(const auto preview=receiver.preview(host))out.preview=track(*preview);
            }
        }
    }
    template<class Receiver>
    bool command_result(const sdk::HostApi* host,Receiver& receiver,radio::Result result) noexcept {
        if(result==radio::Result::ok)return true;
        // Nonmutating failure never abandons ownership of the prior receiver.
        if(result==radio::Result::unavailable||result==radio::Result::invalid_selection||result==radio::Result::invalid_volume||
           (result==radio::Result::not_ready&&receiver.state()==radio::State::ready))return false;
        const auto closed=receiver.close(host);enabled_=false;close_unconfirmed_=closed!=radio::Result::ok;
        if(host){sdk::Context c(host);c.log(sdk::LogLevel::warning,closed==radio::Result::ok?
            "Palmetto radio fault: owned output muted; scene replacement required.":"Palmetto radio fault: output silence unconfirmed; scene replacement required.");}
        return false;
    }
#endif
    void publish(const sdk::HostApi* host) const noexcept {
        if(!observer_)return;
        radio_display::Snapshot out{};out.output_close_unconfirmed=close_unconfirmed_;
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
        if(local_)fill_snapshot(host,*local_,out);
        else if(controller_)fill_snapshot(host,*controller_,out);
#else
        (void)host;
#endif
        observer_(out);
    }
public:
    bool start(const sdk::HostApi* host,const SceneSpec& scene,const SceneRoles& roles) {
        if(enabled_||close_unconfirmed_)return false;
        observer_=scene.radio_observer;clear_aim();close_unconfirmed_=false;
        if(scene.own_radio.empty()&&!scene.local_radio.present())
            return scene.radio_wheel_slots.empty()&&!observer_; // no fake availability
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
        if(!scene.existing_radio_probe.empty())return false; // no legacy receiver adoption
        const auto reserved=[&](sdk::EntityId id){
            for(auto r:{roles.project,roles.environment,roles.spawn,roles.actor,roles.camera,roles.vehicle})if(vice_bridge::equal(id,r))return true;
            for(auto r:roles.npcs)if(vice_bridge::equal(id,r))return true;
            const auto collision=[&](std::string_view role){const auto p=parse_uuid(role);return p&&vice_bridge::equal(*p,id);};
            if(collision(scene.commerce.vendor)||collision(scene.commerce.drop_surface))return true;
            for(const auto& npc:scene.commerce.npcs)for(const auto role:npc.proxies)if(collision(role))return true;
            return false;
        };
        if(scene.local_radio.present()){
            const auto& local=scene.local_radio;const auto probe=parse_uuid(local.output_probe);
            if(!scene.own_radio.empty()||!local.factory||!probe||reserved(*probe)||
               !wheel_.configure(local.expected_stations,scene.radio_wheel_slots))return false;
            local_=std::make_unique<radio::LocalSession>(*probe,local.factory,local.expected_stations);
            enabled_=local_->start(host)==radio::Result::ok;return enabled_;
        }
        if(!wheel_.configure(scene.own_radio.size(),scene.radio_wheel_slots))return false;
        std::vector<radio::Station> catalog;
        for(const auto& station:scene.own_radio){
            if(station.cues.empty()||station.cues.size()>radio::Controller::max_cues_per_station)return false;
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
        clear_aim();
        if(enabled_&&local_){local_->cancel_selector();(void)command_result(host,*local_,local_->cancel_writable(host));}
        else if(enabled_&&controller_){controller_->cancel_selector();(void)command_result(host,*controller_,controller_->set_cabin_active(host,false));}
        else {
            const auto retry=[&](auto& receiver){
                if(receiver&&receiver->state()==radio::State::faulted){
                    close_unconfirmed_=receiver->close(host)!=radio::Result::ok;
                    if(close_unconfirmed_&&host){sdk::Context c(host);c.log(sdk::LogLevel::warning,"Palmetto radio cancellation: output silence unconfirmed.");}
                }
            };
            retry(local_);retry(controller_);
        }
#else
        (void)host;
#endif
        publish(host);
    }
private:
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
    template<class Receiver>
    void update_receiver(const sdk::HostApi* host,Receiver& receiver,bool mounted,const PadIntent& pad,const KeyboardIntent& keyboard) noexcept {
        if(!command_result(host,receiver,receiver.set_cabin_active(host,mounted)))return;
        if(!mounted||!receiver.accepts_host(host)){receiver.cancel_selector();clear_aim();return;}
        if(keyboard.radio_next&&!command_result(host,receiver,receiver.next(host)))return;
        if(keyboard.radio_off&&!command_result(host,receiver,receiver.tune(host,std::nullopt)))return;
        if(pad.radio_open&&receiver.open_selector()){
            clear_aim();if(receiver.tuned())aimed_slot_=wheel_.slot_of(*receiver.tuned());
        }
        if(pad.radio_cancel&&receiver.selector_open()){
            receiver.cancel_selector();clear_aim();return;
        }
        if(pad.radio_off&&receiver.selector_open()){
            clear_aim();(void)receiver.hover(std::nullopt);
        }else if(pad.radio_off&&!command_result(host,receiver,receiver.tune(host,std::nullopt)))return;
        else if(receiver.selector_open()){
            if(const auto aimed=wheel_.aimed_slot(pad.look.x,pad.look.z,last_sector_)){
                aimed_slot_=last_sector_=aimed;empty_hover_=!wheel_.slots[*aimed];
                if(!empty_hover_)(void)receiver.hover(wheel_.slots[*aimed]);
            }
        }
        if(pad.radio_confirm&&receiver.selector_open()){
            if(empty_hover_)receiver.cancel_selector(); // Empty segment never selects Off or previous hover.
            else (void)command_result(host,receiver,receiver.commit_selector(host));
            if(!receiver.selector_open())clear_aim();
        }
    }
#endif
public:
    void update(const sdk::HostApi* host,bool mounted,const PadIntent& pad,const KeyboardIntent& keyboard) noexcept {
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
        if(enabled_&&local_)update_receiver(host,*local_,mounted,pad,keyboard);
        else if(enabled_&&controller_)update_receiver(host,*controller_,mounted,pad,keyboard);
#else
        (void)mounted;(void)pad;(void)keyboard;
#endif
        publish(host);
    }
    void close_writable(const sdk::HostApi* host) noexcept {
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
        if(local_){close_unconfirmed_=local_->close(host)!=radio::Result::ok;local_.reset();}
        if(controller_&&(controller_->state()==radio::State::ready||controller_->state()==radio::State::faulted)){
            const auto closed=controller_->close(host);close_unconfirmed_=closed!=radio::Result::ok;
            if(closed!=radio::Result::ok&&host){sdk::Context c(host);c.log(sdk::LogLevel::warning,"Palmetto radio close: output silence unconfirmed.");}
        }
        controller_.reset();
#else
        (void)host;
#endif
        enabled_=false;clear_aim();publish(nullptr);
    }
    // Actual VICE stop callback is read-only. Do not call control_audio here;
    // writable focus/device/update cancellation owns muting, then the host
    // tears down the scene. Rebuilding a fresh controller needs fresh scene.
    void release_after_stop() noexcept {
#if PALMETTO_REVIEWED_RADIO_SOURCE_AVAILABLE
        // Native provider owns an independent device, no VICE writes. It
        // must dispose its queue even in the host's read-only stop phase.
        if(local_){close_unconfirmed_=local_->close(nullptr)!=radio::Result::ok;local_.reset();}
        controller_.reset();
#endif
        enabled_=false;clear_aim();publish(nullptr);
    }
};
} // namespace palmetto
