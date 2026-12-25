#pragma once
#include "radio_display.hpp"
#include <memory>
namespace palmetto::radio_display {
// Game-owned native provider, not a VICE ABI extension. Only an explicitly
// staged, owner-local binding may supply a factory. Generic/public scenes
// supply none. Opening media/device is forbidden until real host output.
class LocalProvider {
public:
    virtual ~LocalProvider()=default;
    virtual bool prepare() noexcept=0;
    virtual std::size_t station_count() const noexcept=0;
    virtual std::size_t cue_count(Station) const noexcept=0;
    virtual std::string_view station_label(Station) const noexcept=0;
    virtual std::optional<Track> observe(Station) const noexcept=0;
    // Refreshed on each authorized update. False audible must mute/stop the
    // device promptly WITHOUT resetting broadcast epoch. False result means
    // fault; the caller closes this provider, with no alternate receiver.
    virtual bool set_receiver(Selection selected,bool audible) noexcept=0;
    // Dispose owned device and media handles; explicit success/failure.
    virtual bool close() noexcept=0;
};
using LocalFactory=std::unique_ptr<LocalProvider>(*)() noexcept;
struct LocalRadioSpec {
    LocalFactory factory=nullptr;
    std::size_t expected_stations=0;
    std::string_view output_probe{}; // dedicated silent stopped unbound host emitter
    [[nodiscard]] bool present() const noexcept {return factory||expected_stations||!output_probe.empty();}
};
}
