#pragma once
#include "pinna_pods.hpp"
#include "radio.hpp"

namespace palmetto::pinna {
// Game-owned observations. Device ownership, actual attachment and both
// reviewed player slots must be current; gameplay owns prompts/raw input.
struct PlaybackContext {
    SceneGeneration scene=0;
    CharacterObservation character{};
    ControlOwner owner=ControlOwner::none;
    bool active=false,focused=false,device_lost=false;
    bool radio_actions_available=false;
    EarBindings player_ears{};
};
struct VisualIntent {
    PairId pair=0;
    EarBindings bindings{};
    bool show_left=false,show_right=false;
    [[nodiscard]] bool worn() const noexcept {return pair&&bindings.valid()&&show_left&&show_right;}
    [[nodiscard]] std::optional<std::uint64_t> binding(EarSlot slot) const noexcept {
        if(!worn())return std::nullopt;
        if(slot==EarSlot::left)return bindings.left;
        if(slot==EarSlot::right)return bindings.right;
        return std::nullopt;
    }
};

class Listener final {
    Inventory& inventory_;
    radio::Controller& radio_;
    const SceneGeneration scene_;
    bool personal_requested_=false;
    radio::ReceiverRoute selector_route_=radio::ReceiverRoute::none;
    VisualIntent visual_{};

    using Route=radio::ReceiverRoute;
    [[nodiscard]] bool same_scene(const PlaybackContext& c) const noexcept {
        return scene_&&c.scene==scene_&&inventory_.scene()==scene_;
    }
    [[nodiscard]] Route eligible_receiver(const PlaybackContext& c) const noexcept {
        if(!same_scene(c)||!c.active||!c.focused||c.device_lost||!usable(c.character))return Route::none;
        if(c.character.attached&&c.owner==ControlOwner::vehicle)return Route::cabin;
        if(!c.character.attached&&c.owner==ControlOwner::character&&inventory_.owns_pair()&&c.player_ears.valid())
            return Route::personal;
        return Route::none;
    }
    [[nodiscard]] Route input_receiver(const PlaybackContext& c) const noexcept {
        return c.radio_actions_available?eligible_receiver(c):Route::none;
    }
    void refresh_visual(const radio::sdk::HostApi* host,const PlaybackContext& c) noexcept {
        visual_={};
        if(personal_requested_&&eligible_receiver(c)==Route::personal&&
            radio_.state()==radio::State::ready&&radio_.receiver_route()==Route::personal&&radio_.tuned()&&radio_.current(host))
            visual_={inventory_.owned_pair(),c.player_ears,true,true};
    }
    [[nodiscard]] radio::Result rejected(radio::Result r) noexcept {
        visual_={};
        // A rejected scene/host is not authority to close another receiver's
        // current selector. Discard only this listener's local presentation.
        if(r==radio::Result::scene_not_owned||r==radio::Result::unsupported_host||
           radio_.state()!=radio::State::ready){
            selector_route_=Route::none;personal_requested_=false;return r;
        }
        cancel_selector();return r;
    }
public:
    // References the existing already-authorized program bank. Never creates
    // a station, binds another output, reads music, controls transport or
    // adopts a new loaded scene. Exactly one Listener/RadioPort command owner.
    explicit Listener(Inventory& inventory,radio::Controller& controller) noexcept
        :inventory_(inventory),radio_(controller),scene_(inventory.scene()) {}
    Listener(const Listener&)=delete;
    Listener& operator=(const Listener&)=delete;
    [[nodiscard]] bool personal_requested() const noexcept{
        return inventory_.scene()==scene_&&radio_.state()==radio::State::ready&&radio_.tuned()&&personal_requested_;
    }
    [[nodiscard]] VisualIntent visual() const noexcept{
        return personal_requested()&&radio_.receiver_route()==Route::personal?visual_:VisualIntent{};
    }
    [[nodiscard]] bool selector_open() const noexcept{
        return inventory_.scene()==scene_&&radio_.state()==radio::State::ready&&
            selector_route_!=Route::none&&radio_.selector_open();
    }
    [[nodiscard]] std::optional<radio::NowPlaying> preview(const radio::sdk::HostApi* host) const noexcept {
        return selector_open()?radio_.preview(host):std::nullopt;
    }
    void cancel_selector() noexcept {
        if(selector_route_!=Route::none&&inventory_.scene()==scene_)radio_.cancel_selector();
        selector_route_=Route::none;
    }
    // Called once with current authoritative state. Car has precedence;
    // eligible previously chosen personal listening resumes from the exact
    // same tuned program on foot. No automatic personal choice on pickup.
    [[nodiscard]] radio::Result synchronize(const radio::sdk::HostApi* host,const PlaybackContext& c) noexcept {
        if(!same_scene(c)){
            personal_requested_=false;
            return rejected(radio::Result::scene_not_owned);
        }
        if(radio_.state()!=radio::State::ready)return rejected(radio::Result::not_ready);
        // Check host before any mutation of shared selector state or route.
        if(!radio_.accepts_host(host))return rejected(radio::Result::unsupported_host);
        if(!radio_.tuned())personal_requested_=false;
        const auto eligible=eligible_receiver(c);
        if(selector_route_!=Route::none&&selector_route_!=input_receiver(c))cancel_selector();
        const auto route=eligible==Route::cabin?Route::cabin:
            eligible==Route::personal&&personal_requested_&&radio_.tuned()?Route::personal:Route::none;
        const auto result=radio_.set_receiver_route(host,route);
        if(result!=radio::Result::ok)return rejected(result);
        refresh_visual(host,c);return result;
    }
    // Merely opening/highlighting a station is not listening/equip. Use
    // current game context and same existing radio selector/hover semantics.
    [[nodiscard]] bool open_selector(const radio::sdk::HostApi* host,const PlaybackContext& c) noexcept {
        if(synchronize(host,c)!=radio::Result::ok||input_receiver(c)==Route::none||radio_.selector_open())return false;
        if(!radio_.open_selector())return false;
        selector_route_=input_receiver(c);return true;
    }
    [[nodiscard]] bool hover(radio::Selection selection) noexcept {
        return selector_open()&&radio_.hover(selection);
    }
    [[nodiscard]] radio::Result commit_selector(const radio::sdk::HostApi* host,const PlaybackContext& c) noexcept {
        const auto synced=synchronize(host,c);
        if(synced!=radio::Result::ok)return synced;
        const auto mode=input_receiver(c);
        if(!selector_open()||mode==Route::none||mode!=selector_route_){cancel_selector();return radio::Result::not_ready;}
        const auto selection=radio_.hovered();
        const auto route=mode==Route::personal&&!selection?Route::none:mode;
        const auto result=radio_.commit_selector(host,route);
        if(result!=radio::Result::ok)return rejected(result);
        selector_route_=Route::none;
        if(!selection)personal_requested_=false;
        else if(mode==Route::personal)personal_requested_=true;
        refresh_visual(host,c);
        return result;
    }
    // Off is a true null selection, not transport stop. Ownership persists
    // and both buds stow, including when switching Off in the cabin.
    [[nodiscard]] radio::Result off(const radio::sdk::HostApi* host,const PlaybackContext& c) noexcept {
        const auto synced=synchronize(host,c);
        if(synced!=radio::Result::ok)return synced;
        const auto mode=input_receiver(c);
        if(mode==Route::none)return radio::Result::not_ready;
        const auto result=radio_.select_receiver(host,std::nullopt,mode==Route::cabin?Route::cabin:Route::none);
        if(result!=radio::Result::ok)return rejected(result);
        personal_requested_=false;cancel_selector();visual_={};return result;
    }
};
} // namespace palmetto::pinna
