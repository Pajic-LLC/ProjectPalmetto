#include "palmetto/runtime_module.hpp"
#include "scene_bindings.hpp"
#include <new>

// An explicitly staged external provider remains exclusive for the existing
// neutral smoke contract. Ordinary modules use the shared VICE gamepad-v1
// optional callback and retain keyboard fallback on older hosts.
#if __has_include("palmetto_local_pad_provider.hpp")
#include "palmetto_local_pad_provider.hpp"
#else
inline constexpr palmetto::PadSample(*sample_palmetto_native_pad)() noexcept=nullptr;
#endif

namespace {
namespace sdk=vice::runtime::module;
using Runtime=palmetto::RuntimeModule;
void error(const sdk::HostApi* host) noexcept {
    if(host){sdk::Context c(host);c.log(sdk::LogLevel::error,"Palmetto module callback failed.");}
}
bool start(void* state,const sdk::HostApi* host) noexcept {
    if(!state||!host)return false;
    try{return static_cast<Runtime*>(state)->start(host);}catch(...){error(host);return false;}
}
void event(void* state,const sdk::HostApi* host,const sdk::Event* value) noexcept {
    if(state&&host&&value&&value->size>=sizeof(sdk::Event))static_cast<Runtime*>(state)->event(host,*value);
}
void update(void* state,const sdk::HostApi* host,double delta) noexcept {
    if(state&&host)static_cast<Runtime*>(state)->update(host,delta);
}
void frame(void* state,const sdk::HostApi*,sdk::Frame* value) noexcept {
    if(state&&value&&value->size>=offsetof(sdk::Frame,clear_color)+sizeof(sdk::Color))static_cast<Runtime*>(state)->frame(*value);
}
void stop(void* state,const sdk::HostApi* host) noexcept {
    if(state&&host)static_cast<Runtime*>(state)->stop(host);
}
void destroy(void* state) noexcept {delete static_cast<Runtime*>(state);}
} // namespace

// Documented append-only VICE ModuleApi entrypoint. Callbacks retain no host
// pointer; the raw callback table is needed only for the optional real radio
// adapter's per-callback capability/ownership checks.
extern "C" VICE_GAME_MODULE_EXPORT bool vice_game_module_load(std::uint32_t version,
    const sdk::HostApi* host,sdk::ModuleApi* output) noexcept {
    if(!host||!output||version!=sdk::abi_version||host->abi_version!=sdk::abi_version||host->size<sdk::host_api_v1_size)return false;
    try{
        auto* state=new(std::nothrow) Runtime(palmetto_scene_spec(),sample_palmetto_native_pad);
        if(!state)return false;
        sdk::ModuleApi result{};result.state=state;result.start=&start;result.event=&event;result.update=&update;
        result.frame=&frame;result.stop=&stop;result.destroy=&destroy;*output=result;return true;
    }catch(...){error(host);return false;}
}
// SDK host tests presence of this public opt-in. The runtime only makes a real
// first-person request after a matching camera pose and exact world clock read.
extern "C" VICE_GAME_MODULE_EXPORT void vice_enable_local_first_person_v1() noexcept {}

// Optional generic VICE SDK opt-ins required only when a private stage header
// is staged alongside the public runtime (vehicle frame poses, drive-tire
// control, cabin fixtures, motor acoustics and motor takes).
#if defined(__has_include) && __has_include("palmetto/palmetto_private_stage.hpp")
extern "C" VICE_GAME_MODULE_EXPORT void vice_enable_frame_poses_v1() noexcept {}
extern "C" VICE_GAME_MODULE_EXPORT void vice_enable_drive_v1() noexcept {}
extern "C" VICE_GAME_MODULE_EXPORT void vice_enable_cabin_v1() noexcept {}
extern "C" VICE_GAME_MODULE_EXPORT void vice_enable_motor_take_v1() noexcept {}
extern "C" VICE_GAME_MODULE_EXPORT void vice_enable_motor_acoustics_v1() noexcept {}
#endif

// Optional shared native gamepad capability. A module with an explicitly
// staged external provider must not even instantiate the host's poller.
#if !__has_include("palmetto_local_pad_provider.hpp")
extern "C" VICE_GAME_MODULE_EXPORT void vice_enable_gamepad_v1() noexcept {}
#endif
