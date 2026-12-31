#pragma once
#include <vice/runtime/module_api.hpp>
#if defined(__has_include) && __has_include(<vice/runtime/motor_drivetrain.hpp>)
#include <vice/runtime/motor_drivetrain.hpp>
#define PALMETTO_HAS_MOTOR_DRIVETRAIN 1
#else
#define PALMETTO_HAS_MOTOR_DRIVETRAIN 0
#endif
#if defined(__has_include) && __has_include("palmetto_private_vehicle_profile.hpp")
#include "palmetto_private_vehicle_profile.hpp"
#define PALMETTO_HAS_PRIVATE_VEHICLE_PROFILE 1
#else
#define PALMETTO_HAS_PRIVATE_VEHICLE_PROFILE 0
#endif
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace palmetto {
namespace sdk = vice::runtime::module;

#if PALMETTO_HAS_MOTOR_DRIVETRAIN
namespace vehicles = sdk::gameplay::vehicles;

// Generic public arcade-car drivetrain and launch control profile.
// Contains no licensed or vehicle-specific tuning; private stages may supply
// palmetto_private_vehicle_profile.hpp optionally.
inline vehicles::CouplingProfile default_public_coupling_profile() noexcept {
    vehicles::CouplingProfile p{};
    p.motor = sdk::MotorTune{}; // VICE public generic 6-speed defaults
    p.launch_ticks = 90;             // 0.75s launch assist after handbrake+throttle rev
    p.neutral_rev_speed = 0.8F;
    p.launch_max_speed = 4.0F;
    p.launch_min_pedal = 0.35F;
    p.launch_min_rpm_fraction = 0.45F;
    return p;
}

class VehicleDrivetrainHud final {
    vehicles::MotorDrivetrain drivetrain_{};
    bool configured_ = false;
    bool hud_active_ = false;

public:
    bool configure(const vehicles::CouplingProfile& profile = default_public_coupling_profile()) noexcept {
        configured_ = drivetrain_.configure(profile);
        return configured_;
    }

    void reset() noexcept {
        drivetrain_.reset_running();
    }

    [[nodiscard]] bool configured() const noexcept { return configured_; }

    [[nodiscard]] vehicles::LinkedDrive step(const sdk::VehicleSnapshot& measured,
                                             float forward_pedal,
                                             float reverse_pedal,
                                             bool handbrake,
                                             float resolved_throttle,
                                             float resolved_brake,
                                             bool service_brake,
                                             bool force_authority,
                                             double dt) noexcept {
        if (!configured_) return {};
        const vehicles::MotorDemand demand{
            std::clamp(forward_pedal, 0.0F, 1.0F),
            std::clamp(reverse_pedal, 0.0F, 1.0F),
            handbrake
        };
        const vehicles::ResolvedDrive resolved{resolved_throttle, resolved_brake, service_brake};
        return drivetrain_.step(measured, demand, resolved, true, force_authority, dt);
    }

    void publish_hud(sdk::Context& c, sdk::EntityId actor, sdk::EntityId carrier,
                     std::uint64_t world_ticks, const vehicles::LinkedDrive& drive) noexcept {
        if (!drive.valid) { clear_hud(c); return; }
        sdk::DeveloperVehicleTelemetry pkt{};
        pkt.size = sizeof(pkt);
        pkt.actor = actor;
        pkt.carrier = carrier;
        pkt.world_ticks = world_ticks;
        pkt.flags = 0;
        if (std::isfinite(drive.rpm) && drive.rpm >= 100.0F && drive.rpm <= 30000.0F) {
            pkt.modeled_rpm = drive.rpm;
            pkt.flags |= sdk::developer_vehicle_rpm;
        }
        if (drive.estimated_gear >= -1 && drive.estimated_gear <= 10) {
            pkt.modeled_gear = drive.estimated_gear;
            pkt.flags |= sdk::developer_vehicle_gear;
        }
        if (drive.has_requested_force && std::isfinite(drive.requested_force_n)) {
            pkt.requested_force_n = drive.requested_force_n;
            pkt.flags |= sdk::developer_vehicle_force;
        }
        (void)c.publish_developer_vehicle_hud(pkt);
        hud_active_ = true;
    }

    void clear_hud(sdk::Context& c) noexcept {
        if (!hud_active_) return;
        sdk::DeveloperVehicleTelemetry empty{};
        empty.size = sizeof(empty);
        (void)c.publish_developer_vehicle_hud(empty);
        hud_active_ = false;
    }
};
#else
class VehicleDrivetrainHud final {
public:
    bool configure() noexcept { return false; }
    void reset() noexcept {}
    [[nodiscard]] bool configured() const noexcept { return false; }
    void clear_hud(sdk::Context&) noexcept {}
};
#endif

} // namespace palmetto
