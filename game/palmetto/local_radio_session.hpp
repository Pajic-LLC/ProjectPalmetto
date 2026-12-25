#pragma once
#include "radio.hpp"
#include "local_radio_provider.hpp"
namespace palmetto::radio {
// Separate native file-backed route. It borrows the actual scene's audio
// capability proof but never binds, writes or adopts a World audio emitter.
// One private provider owns the station bank and device; no cooked fallback.
class LocalSession {
    sdk::EntityId probe_{};
    radio_display::LocalFactory factory_=nullptr;
    std::size_t expected_=0;
    void* host_context_=nullptr;
    std::unique_ptr<radio_display::LocalProvider> provider_;
    State state_=State::fresh;
    Selection tuned_{},hovered_{};
    bool cabin_=false,active_output_=false,selector_=false;
    [[nodiscard]] bool same_host(const sdk::HostApi* host) const noexcept {
        return host&&host->abi_version==sdk::abi_version&&host->context&&host->context==host_context_;
    }
    [[nodiscard]] std::optional<bool> probe_output(const sdk::HostApi* host) const noexcept {
        if(!same_host(host))return {};
        sdk::Context c(host);sdk::AudioSnapshot audio{};sdk::AudioProgramSnapshot program{};
        if(c.read_audio(probe_,audio)!=sdk::Result::success||audio.size<sizeof(audio)||audio.playing!=0||
           audio.gain!=0||audio.output_active>1||!std::isfinite(audio.duration)||audio.duration<=0||
           c.read_audio_program(probe_,program)!=sdk::Result::not_found)return {};
        return audio.output_active==1;
    }
    [[nodiscard]] std::optional<radio_display::Track> read(StationId id) const noexcept {
        if(!provider_||id>=expected_)return {};
        const auto value=provider_->observe(id);const auto count=provider_->cue_count(id);
        if(!value||value->station!=id||value->label.empty()||value->label!=provider_->station_label(id)||
           !count||count>Controller::max_cues_per_station||value->program.size<sizeof(value->program)||
           value->program.cue_count!=count||value->program.cue_index>=count||
           !value->program.cycle_frames||value->program.program_frame>=value->program.cycle_frames||
           value->program.cue_frame>value->program.program_frame||
           (value->sample_rate!=44100&&value->sample_rate!=48000)||
           value->title.empty()||value->creator.empty()||!std::isfinite(value->requested_gain)||value->requested_gain<0||value->requested_gain>1)return {};
        return value;
    }
    Result fault() noexcept {
        if(provider_){const bool closed=provider_->close();if(closed)provider_.reset();}
        state_=State::faulted;active_output_=cabin_=false;tuned_.reset();cancel_selector();
        return Result::host_failure;
    }
    [[nodiscard]] bool valid_selection(Selection selected) const noexcept{return !selected||*selected<expected_;}
public:
    LocalSession(sdk::EntityId probe,radio_display::LocalFactory factory,std::size_t expected) noexcept
        :probe_(probe),factory_(factory),expected_(expected){}
    ~LocalSession(){if(provider_)(void)provider_->close();}
    LocalSession(const LocalSession&)=delete;LocalSession& operator=(const LocalSession&)=delete;
    [[nodiscard]] State state() const noexcept{return state_;}
    [[nodiscard]] bool accepts_host(const sdk::HostApi* host) const noexcept {
        return state_==State::ready&&active_output_&&provider_&&same_host(host);
    }
    [[nodiscard]] Selection tuned() const noexcept{return tuned_;}
    [[nodiscard]] bool cabin_active() const noexcept{return cabin_&&active_output_;}
    [[nodiscard]] bool selector_open() const noexcept{return selector_;}
    [[nodiscard]] Selection hovered() const noexcept{return hovered_;}
    [[nodiscard]] std::size_t station_count() const noexcept{return expected_;}
    [[nodiscard]] std::string_view station_label(StationId id) const noexcept{return provider_&&id<expected_?provider_->station_label(id):std::string_view{};}
    [[nodiscard]] Result start(const sdk::HostApi* host) noexcept {
        if(state_!=State::fresh||!host||!factory_||!expected_||expected_>Controller::max_stations)return Result::unsupported_host;
        host_context_=host->context;
        // At startup output is often inactive; actual VICE starts its native
        // device only after the first drawable. Headless never invokes factory.
        if(!probe_output(host).has_value())return Result::scene_not_owned;
        state_=State::ready;return Result::ok;
    }
    [[nodiscard]] Result set_cabin_active(const sdk::HostApi* host,bool mounted) noexcept {
        if(state_!=State::ready)return Result::not_ready;
        const auto proof=probe_output(host);if(!proof)return fault();
        if(!*proof){
            if(provider_&&!provider_->set_receiver(tuned_,false))return fault();
            active_output_=cabin_=false;cancel_selector();return Result::ok;
        }
        if(!provider_){
            provider_=factory_();
            if(!provider_||!provider_->prepare()||provider_->station_count()!=expected_)return fault();
            for(StationId i=0;i<expected_;++i)if(!read(i))return fault(); // all stations, no partial fallback
        }
        active_output_=true;
        if(!provider_->set_receiver(tuned_,mounted&&tuned_.has_value()))return fault();
        cabin_=mounted;if(!mounted)cancel_selector();return Result::ok;
    }
    [[nodiscard]] Result cancel_writable(const sdk::HostApi* host) noexcept {
        if(state_!=State::ready)return Result::not_ready;
        const auto proof=probe_output(host);if(!proof)return fault();
        if(provider_&&!provider_->set_receiver(tuned_,false))return fault();
        active_output_=*proof&&provider_!=nullptr;cabin_=false;cancel_selector();return Result::ok;
    }
    [[nodiscard]] Result tune(const sdk::HostApi* host,Selection selected) noexcept {
        if(!accepts_host(host))return Result::not_ready;
        if(!valid_selection(selected))return Result::invalid_selection;
        if(selected&&!read(*selected))return Result::unavailable;
        if(selected==tuned_)return Result::ok;
        if(!provider_->set_receiver(selected,cabin_&&selected.has_value()))return fault();
        tuned_=selected;return Result::ok;
    }
    [[nodiscard]] Result next(const sdk::HostApi* host) noexcept {
        return tune(host,tuned_&&*tuned_+1==expected_?Selection{}:Selection{tuned_?*tuned_+1:0});
    }
    [[nodiscard]] bool open_selector() noexcept {
        if(state_!=State::ready||!active_output_||!provider_||!cabin_)return false;
        selector_=true;hovered_=tuned_;return true;
    }
    [[nodiscard]] bool hover(Selection selected) noexcept {
        if(!selector_||!valid_selection(selected))return false;
        hovered_=selected;return true;
    }
    void cancel_selector() noexcept{selector_=false;hovered_.reset();}
    [[nodiscard]] Result commit_selector(const sdk::HostApi* host) noexcept {
        if(!selector_)return Result::not_ready;
        const auto r=tune(host,hovered_);if(r==Result::ok)cancel_selector();return r;
    }
    [[nodiscard]] std::optional<NowPlaying> observe(const sdk::HostApi* host,StationId id) const noexcept {
        if(!accepts_host(host))return {};
        const auto value=read(id);if(!value)return {};
        return NowPlaying{id,value->label,value->title,value->creator,value->program,tuned_==id,
            cabin_&&tuned_==id?value->requested_gain:0,value->sample_rate};
    }
    [[nodiscard]] std::optional<NowPlaying> current(const sdk::HostApi* host) const noexcept {return tuned_?observe(host,*tuned_):std::nullopt;}
    [[nodiscard]] std::optional<NowPlaying> preview(const sdk::HostApi* host) const noexcept {return selector_&&hovered_?observe(host,*hovered_):std::nullopt;}
    [[nodiscard]] Result close(const sdk::HostApi*) noexcept {
        const bool ok=!provider_||provider_->close();if(ok)provider_.reset();
        active_output_=cabin_=false;tuned_.reset();cancel_selector();state_=ok?State::closed:State::faulted;
        return ok?Result::ok:Result::host_failure;
    }
};
} // namespace palmetto::radio
