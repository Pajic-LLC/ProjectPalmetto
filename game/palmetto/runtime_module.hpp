#pragma once
#include "scene_roles.hpp"
#include "native_input.hpp"
#if defined(PALMETTO_REQUIRE_VEHICLE_LAMPS) && !defined(VICE_GAME_SDK_VEHICLE_LAMP_DRIVER_V1)
#error "This vehicle lighting playtest requires the reviewed VICE vehicle lamp SDK."
#endif
#include "radio_port.hpp"
#include "commerce_port.hpp"
#include "signature_emote.hpp"
#include "vehicle_drivetrain_hud.hpp"
#if defined(__has_include) && __has_include(<vice/runtime/standard_gameplay_camera.hpp>)
#include <vice/runtime/standard_gameplay_camera.hpp>
#define PALMETTO_HAS_STANDARD_CAMERA 1
#else
#define PALMETTO_HAS_STANDARD_CAMERA 0
#endif
namespace palmetto {
struct PrivateVehicleInput {
    vice::runtime::module::EntityId vehicle{};
    vice::runtime::module::EntityId actor{};
    vice::runtime::module::EntityId camera{};
    std::uint64_t world_ticks=0;
    double dt=0.0;
    float forward_pedal=0.0F;
    float reverse_pedal=0.0F;
    float brake_pedal=0.0F;
    float steer=0.0F;
    bool handbrake=false;
    bool service_brake=false;
    bool toggle_lamps=false;
    bool focused=true;
    bool seated=false;
    bool first_person=false;
    bool looking_back=false;
};
} // namespace palmetto

#if defined(__has_include) && __has_include("palmetto_private_stage.hpp")
#include "palmetto_private_stage.hpp"
#define PALMETTO_HAS_PRIVATE_STAGE 1
#else
#define PALMETTO_HAS_PRIVATE_STAGE 0
#endif
#include <algorithm>
#include <array>
#include <optional>
#include <cmath>
#include <chrono>
#if __has_include("palmetto_smoke_observer.hpp")
#include "palmetto_smoke_observer.hpp"
#endif

namespace palmetto {
inline constexpr double fixed_tick=1.0/120.0;
inline constexpr float pi=3.14159265358979323846F;
inline float wrap_angle(float x) noexcept {return std::remainder(x,2*pi);}
inline Planar view_forward(float yaw) noexcept {return {std::sin(yaw),std::cos(yaw)};}
inline Planar world_move(Planar local,float yaw) noexcept {
    const auto f=view_forward(yaw);return limited({f.x*local.z+f.z*local.x,f.z*local.z-f.x*local.x},1);
}
inline sdk::Quaternion look_rotation(float yaw,float pitch) noexcept {
    // Camera's local -Z looks toward world view direction; Y is up.
    const float a=(yaw+pi)*0.5F,b=pitch*0.5F;
    return {std::cos(a)*std::sin(b),std::sin(a)*std::cos(b),-std::sin(a)*std::sin(b),std::cos(a)*std::cos(b)};
}
inline sdk::Vector3 rotated(const float q[4],sdk::Vector3 v) noexcept {
    const auto cross=[](sdk::Vector3 a,sdk::Vector3 b){return sdk::Vector3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
    const sdk::Vector3 u{q[0],q[1],q[2]};const auto a=cross(u,v),b=cross(u,a);
    return {v.x+2*(q[3]*a.x+b.x),v.y+2*(q[3]*a.y+b.y),v.z+2*(q[3]*a.z+b.z)};
}
inline bool line_of_sight(sdk::Context& context,const sdk::EntitySnapshot& from,const sdk::EntitySnapshot& to) noexcept {
    if(from.region!=to.region)return false;
    sdk::SolidRayQuery q{};q.region=from.region;q.excluded=from.id;
    q.origin[0]=from.position[0];q.origin[1]=from.position[1]+0.75;q.origin[2]=from.position[2];
    const double dx=to.position[0]-q.origin[0],dy=to.position[1]+0.75-q.origin[1],dz=to.position[2]-q.origin[2],distance=std::hypot(dx,dy,dz);
    if(!(distance>0.01&&distance<=16))return false;
    q.direction={static_cast<float>(dx/distance),static_cast<float>(dy/distance),static_cast<float>(dz/distance)};
    q.max_distance=static_cast<float>(distance);sdk::SolidRaySnapshot hit{};
    if(context.raycast_solid(q,hit)!=sdk::Result::success||hit.size<sizeof(hit)||hit.hit>1)return false;
    return hit.hit==0||vice_bridge::equal(hit.entity,to.id);
}
class RuntimeModule {
    using PadProvider=PadSample(*)() noexcept;
    SceneSpec spec_;
    PadProvider provider_=nullptr;
    std::optional<SceneRoles> ids_;
    std::optional<ContextSession> session_;
    std::optional<CandidateRigProfile> rig_;
    std::array<std::optional<NpcReaction>,8> npc_{};
    vice_bridge::AnimationRouter animation_;
    KeyboardRouter keyboard_;PadRouter pad_{true};SharedNativePad native_pad_;RadioPort radio_;CommercePort commerce_;
    SignatureEmotePort signature_;
    VehicleDrivetrainHud drivetrain_;
#if PALMETTO_HAS_STANDARD_CAMERA
    sdk::gameplay::CameraController std_camera_{};
    bool std_camera_ready_=false;
#endif
    std::uint64_t world_ticks_=0;
#if defined(VICE_GAME_SDK_VEHICLE_LAMP_DRIVER_V1)
    sdk::VehicleLampDriver lamps_; bool drove_lamps_=false;
#endif
    bool started_=false,window_focus_=true,prior_pad_=false,reported_bad_tick_=false,prior_seated_=false;
    bool arcade_assist_=false;
    float yaw_=0,pitch_=0;
    std::chrono::steady_clock::time_point last_update_{};
    bool pause_pending_=false,x_physical_latched_=false,x_action_admitted_=false;
    float interaction_radius_=0,interaction_vertical_=0;bool interactions_enabled_=false;
    ContextHint last_hint_=ContextHint::unavailable;
    static const char* hint(ContextHint h) noexcept {
        switch(h){
            case ContextHint::on_foot:return "Palmetto: LT / F focus; B box; RT+A kick; A hold jog / tap repeatedly sprint; Space sprint; X hop/use; Y / E enter; View / C camera.";
            case ContextHint::focusing_target:return "Palmetto: B / B quick box; A / Space tap or hold/release comic kick.";
            case ContextHint::focusing_no_target:return "Palmetto: focus has no visible eligible game target.";
            case ContextHint::charging:return "Palmetto: charge held, release A / Space for comic kick.";
            case ContextHint::striking:return "Palmetto: comic interaction in progress.";
            case ContextHint::vehicle:return "Palmetto: vehicle RT throttle, LT brake; Y / E exit; D-pad left / R radio.";
            case ContextHint::unavailable:return "Palmetto: input/scene unavailable.";
        }return "Palmetto: input unavailable.";
    }
    void neutral(sdk::Context& c) noexcept {
        if(!ids_)return;
        sdk::CharacterAttachmentSnapshot a{};
        if(c.read_character_attachment(ids_->actor,a)!=sdk::Result::success||a.size<sizeof(a)||a.attached>1)return;
        if(a.attached){if(vice_bridge::equal(a.carrier,ids_->vehicle))(void)c.control_vehicle(a.carrier,0,0,1);}
        else (void)c.control_character(ids_->actor,{},0);
    }
    static void neutral_owned_dummy(sdk::Context& c,sdk::EntityId id) noexcept {
        sdk::CharacterAttachmentSnapshot attached{};
        if(c.read_character_attachment(id,attached)==sdk::Result::success&&attached.size>=sizeof(attached)&&attached.attached==0)
            (void)c.control_character(id,{},0);
    }
    void cancel(const sdk::HostApi* host,sdk::Context& c) noexcept {
        if(session_){session_->cancel_input();}
        commerce_.cancel();
        signature_.cancel_input();drivetrain_.clear_hud(c);drivetrain_.reset();
#if PALMETTO_HAS_STANDARD_CAMERA
        std_camera_.reset_input();
#endif
        keyboard_.reset(window_focus_);(void)pad_.step({},false,false,false);prior_pad_=false;
        neutral(c);
#if defined(VICE_GAME_SDK_VEHICLE_LAMP_DRIVER_V1)
        if(ids_&&drove_lamps_){ lamps_.release(c,ids_->vehicle); drove_lamps_=false; }
#endif
        if(ids_&&interactions_enabled_)for(auto id:ids_->npcs)if(vice_bridge::present(id))neutral_owned_dummy(c,id);
        radio_.cancel(host);
    }
    vice_bridge::VehicleBinding vehicle_binding() const noexcept {return {ids_->vehicle,spec_.seat_anchor,spec_.exit_anchor,spec_.mount_reach,spec_.exit_speed,spec_.exit_drop};}
    void camera(sdk::Context& ctx,const vice_bridge::Observation& obs,const MovementIntent& intent,const sdk::EntitySnapshot& actor) noexcept {
        vice_bridge::CameraFrame frame{};frame.camera=ids_->camera;frame.mode=intent.camera;frame.anchor=intent.anchor;
        const auto f=view_forward(yaw_);sdk::EntitySnapshot carrier{};
        if(obs.game.attached&&!read_spatial(ctx,obs.carrier,carrier))return;
        std::array<double,3> center{actor.position[0],actor.position[1]+spec_.actor_eye_height,actor.position[2]};
        if(intent.camera==CameraMode::first_person){
            if(obs.game.attached){const auto eye=rotated(carrier.rotation,spec_.cabin_eye);center={carrier.position[0]+eye.x,carrier.position[1]+eye.y,carrier.position[2]+eye.z};}
            for(unsigned i=0;i<3;++i)frame.pose.position[i]=center[i];
        }else{
            const double distance=obs.game.attached?5.5:4.1,height=obs.game.attached?2.1:1.4;
            const double dx=-f.x*distance,dy=height,dz=-f.z*distance;
            const double length=std::hypot(dx,dy,dz);double fraction=1;
            sdk::SolidRayQuery ray{};ray.region=actor.region;ray.excluded=obs.game.attached?obs.carrier:obs.actor;
            for(unsigned i=0;i<3;++i)ray.origin[i]=center[i];
            ray.direction={static_cast<float>(dx/length),static_cast<float>(dy/length),static_cast<float>(dz/length)};
            ray.max_distance=static_cast<float>(length);sdk::SolidRaySnapshot hit{};
            const auto result=ctx.raycast_solid(ray,hit);
            if(result==sdk::Result::success&&hit.size>=sizeof(hit)&&hit.hit<=1){
                if(hit.hit){if(!std::isfinite(hit.distance)||hit.distance<0||hit.distance>length)return;fraction=std::clamp((hit.distance-0.18)/length,0.0,1.0);if(fraction<0.1)return;}
            }else if(spec_.require_camera_collision)return;
            frame.pose.position[0]=center[0]+dx*fraction;frame.pose.position[1]=center[1]+dy*fraction;frame.pose.position[2]=center[2]+dz*fraction;
        }
        const auto q=look_rotation(yaw_,intent.camera==CameraMode::first_person?pitch_:std::clamp(pitch_-0.32F,-0.9F,0.25F));
        frame.pose.rotation[0]=q.x;frame.pose.rotation[1]=q.y;frame.pose.rotation[2]=q.z;frame.pose.rotation[3]=q.w;
        const auto receipt=vice_bridge::apply_camera(ctx,obs,intent,frame);
        if(intent.camera==CameraMode::first_person&&receipt.pose==sdk::Result::success){
            sdk::WorldClockSnapshot clock{};
            if(ctx.read_world_clock(clock)==sdk::Result::success&&clock.size>=sizeof(clock)){
                sdk::LocalFirstPersonRequest request{};request.world_ticks=clock.ticks;request.actor=obs.actor;request.camera=ids_->camera;
                if(obs.game.attached){request.carrier=obs.carrier;request.carrier_local_eye=spec_.cabin_eye;
                    const auto heading=std::atan2(2*(carrier.rotation[3]*carrier.rotation[1]+carrier.rotation[0]*carrier.rotation[2]),1-2*(carrier.rotation[1]*carrier.rotation[1]+carrier.rotation[2]*carrier.rotation[2]));
                    const auto rel=look_rotation(yaw_-heading,pitch_);request.carrier_local_rotation[0]=rel.x;request.carrier_local_rotation[1]=rel.y;request.carrier_local_rotation[2]=rel.z;request.carrier_local_rotation[3]=rel.w;
                }
                (void)ctx.request_local_first_person(request);
            }
        }
    }
public:
    explicit RuntimeModule(SceneSpec spec,PadProvider provider=nullptr) noexcept:spec_(spec),provider_(provider){}
    bool start(const sdk::HostApi* host) {
        if(started_||!host)return false;
        sdk::Context context(host);ids_=resolve_roles(spec_);
        if(!ids_||!validate_scene(context,spec_,*ids_)){context.log(sdk::LogLevel::error,"Palmetto: required authored role/physics/camera binding unavailable.");return false;}
        sdk::AnimationSnapshot actual_rig{};const auto rig_read=context.read_animation(ids_->actor,actual_rig);
        if(spec_.neutral_fixture){
            if(!exact_neutral_fixture(spec_)||rig_read!=sdk::Result::no_animation){context.log(sdk::LogLevel::error,"Palmetto: synthetic tuning allowed only on exact unrigged neutral fixture.");return false;}
            interaction_radius_=2.0F;interaction_vertical_=1.5F;interactions_enabled_=true;
        }else{
            // A real supplied scene is never allowed to use generic neutral
            // overlap or synthetic animation timing, even with valid roles.
            if(!spec_.reviewed_rig_geometry||(!spec_.interaction&&!spec_.disable_interactions)||(spec_.interaction&&!spec_.interaction->reviewed_geometry)||!spec_.inspected_timing||
               rig_read!=sdk::Result::success||actual_rig.size<sizeof(actual_rig)||!actual_rig.node_count||!actual_rig.part_count){
                context.log(sdk::LogLevel::error,"Palmetto: reviewed rig, geometry and timing required for real scene.");return false;}
            rig_=CandidateRigProfile::from_cooked_catalog(spec_.cooked_rig);
            const auto durations=rig_?rig_->contextual_clip_durations():std::nullopt;
            const auto& tuning=*spec_.inspected_timing;
            const auto ticks=[](double d){return std::lround(d*120.0);};
            if(!rig_||!durations||!rig_->charge_blend(spec_.reviewed_static_charge_pair).configured||
               ticks((*durations)[0])!=tuning.tap.windup_ticks+1+tuning.tap.recovery_ticks||
               ticks((*durations)[1])!=tuning.kick.windup_ticks+1+tuning.kick.recovery_ticks||
               ticks((*durations)[2])!=tuning.punch_windup+1+tuning.punch_recovery){
                context.log(sdk::LogLevel::error,"Palmetto: explicit static pose, clip variants and matched inspected timing required.");return false;}
            const auto end=std::find(std::begin(actual_rig.clip_name),std::end(actual_rig.clip_name),'\0');
            if(end==std::end(actual_rig.clip_name)||!std::isfinite(actual_rig.duration))return false;
            const std::string_view name(actual_rig.clip_name,static_cast<std::size_t>(end-actual_rig.clip_name));
            if(std::none_of(spec_.cooked_rig.begin(),spec_.cooked_rig.end(),[&](const auto& entry){return entry.index==actual_rig.clip&&entry.name==name&&std::abs(entry.duration_seconds-actual_rig.duration)<0.0001;})){
                context.log(sdk::LogLevel::error,"Palmetto: live initial animation does not match verified cooked catalog.");return false;}
            if(spec_.interaction){
                const auto shape_matches=[&](sdk::EntityId id,CapsuleGeometry expected){sdk::CharacterSnapshot actual{};return context.read_character(id,actual)==sdk::Result::success&&matches_capsule(actual,expected);};
                if(!shape_matches(ids_->actor,spec_.interaction->actor))return false;
                for(unsigned n=0;n<ids_->npcs.size();++n)if(vice_bridge::present(ids_->npcs[n])&&!shape_matches(ids_->npcs[n],spec_.interaction->npcs[n]))return false;
                interaction_radius_=spec_.interaction->radius;interaction_vertical_=spec_.interaction->vertical;interactions_enabled_=true;
                arcade_assist_=spec_.interaction->arcade_proximity_assist;
            }else{
                interactions_enabled_=false;
                context.log(sdk::LogLevel::warning,"Palmetto private movement-only stage: NPC interaction geometry unqualified; focus and strikes disabled.");
            }
        }
        session_.emplace(Parameters{},spec_.inspected_timing.value_or(StrikeParameters{}),arcade_assist_);
        pad_.configure_arcade(arcade_assist_);keyboard_.configure_arcade(arcade_assist_);
        for(unsigned n=0;n<ids_->npcs.size();++n)if(vice_bridge::present(ids_->npcs[n]))npc_[n].emplace(n+1);
        if(!commerce_.start(context,spec_,*ids_)){context.log(sdk::LogLevel::error,"Palmetto: explicit commerce roles or activation unavailable.");return false;}
        if(!radio_.start(host,spec_,*ids_)){commerce_.stop();radio_.close_writable(host);context.log(sdk::LogLevel::error,"Palmetto: explicit radio catalog unavailable or not owned.");return false;}
        if(rig_)signature_.configure(spec_.cooked_rig,spec_.signature_emote);
        if(spec_.enable_drivetrain_hud&&!spec_.neutral_fixture)(void)drivetrain_.configure();
        world_ticks_=0;
#if PALMETTO_HAS_STANDARD_CAMERA
        std_camera_ready_=false;
        {
            sdk::EntitySnapshot init_view{},init_actor{},init_car{};
            const auto init_obs=vice_bridge::observe(context,ids_->actor,false);
            if(read_spatial(context,ids_->camera,init_view)&&read_spatial(context,ids_->actor,init_actor)){
                const bool has_car=init_obs.game.attached&&read_spatial(context,init_obs.carrier,init_car);
                std_camera_ready_=std_camera_.restore(context,ids_->camera,init_view,init_actor,has_car?&init_car:nullptr);
                if(std_camera_ready_&&!spec_.neutral_fixture){
                    const sdk::gameplay::VehicleOrbitBounds bounds=spec_.vehicle_orbit_bounds
                        ?sdk::gameplay::VehicleOrbitBounds{spec_.vehicle_orbit_bounds->minimum,spec_.vehicle_orbit_bounds->maximum}
                        :sdk::gameplay::VehicleOrbitBounds{{-0.95F,0.0F,-2.35F},{0.95F,1.45F,2.35F}};
                    (void)std_camera_.configure_vehicle_orbit(ids_->vehicle,bounds);
                }
            }
        }
#endif
#if PALMETTO_HAS_PRIVATE_STAGE && defined(PALMETTO_PRIVATE_STAGE_VEHICLE_V1)
        if(!palmetto_private_stage_start(context,ids_->vehicle)){context.log(sdk::LogLevel::error,"Palmetto: private vehicle stage failed to initialize.");return false;}
#endif
        native_pad_.reset_session();last_update_=std::chrono::steady_clock::now();pause_pending_=false;started_=true;commerce_.activate();context.log(sdk::LogLevel::info,"Palmetto development module: authored scene roles verified; no playable/visual qualification.");return true;
    }
    void event(const sdk::HostApi* host,const sdk::Event& e) noexcept {
        if(!started_||!host||e.size<sizeof(sdk::Event))return;
        sdk::Context c(host);keyboard_.event(e);
#if PALMETTO_HAS_PRIVATE_STAGE && defined(PALMETTO_PRIVATE_STAGE_VEHICLE_V1)
        palmetto_private_stage_event(e);
#endif
        if(e.kind==sdk::EventKind::window_focus_changed){window_focus_=(e.flags&1U)!=0;if(!window_focus_)cancel(host,c);}
#if PALMETTO_HAS_STANDARD_CAMERA
        if(std_camera_ready_){
            if(window_focus_&&e.kind==sdk::EventKind::mouse_button&&e.code==1U)std_camera_.mouse_button((e.flags&1U)!=0);
            if(window_focus_&&e.kind==sdk::EventKind::mouse_move&&std::isfinite(e.delta_x)&&std::isfinite(e.delta_y)&&!prior_pad_)
                std_camera_.mouse_move(static_cast<float>(e.delta_x),static_cast<float>(e.delta_y),false);
            if(window_focus_&&e.kind==sdk::EventKind::key&&(e.flags&1U)!=0&&(e.flags&2U)==0){
                const auto kk=static_cast<sdk::Key>(e.code);
                const bool owner=false; // keyboard camera keys; pad radio ownership is resolved per update
                if(!owner&&(kk==sdk::Key::q||(kk==sdk::Key::r&&!prior_seated_)))std_camera_.nudge(kk==sdk::Key::q?-0.26179939F:0.26179939F,owner);
                if(!owner&&kk==sdk::Key::b&&!arcade_assist_&&!keyboard_.focus_held()&&!prior_seated_)std_camera_.shoulder();
                if(!owner&&kk==sdk::Key::z)std_camera_.change_fov(-0.06981317F,owner);
                if(!owner&&(kk==sdk::Key::v||kk==sdk::Key::n)&&ids_){sdk::EntitySnapshot actor{};if(read_spatial(c,ids_->actor,actor))std_camera_.inspect(actor,kk==sdk::Key::n,owner);}
            }
        }else
#endif
        if(e.kind==sdk::EventKind::mouse_move&&window_focus_&&std::isfinite(e.delta_x)&&std::isfinite(e.delta_y)&&!prior_pad_){
            yaw_=wrap_angle(yaw_+static_cast<float>(std::clamp(e.delta_x,-100.0,100.0))*0.003F);
            pitch_=std::clamp(pitch_-static_cast<float>(std::clamp(e.delta_y,-100.0,100.0))*0.002F,-0.7F,0.7F);
        }
    }
    void update(const sdk::HostApi* host,double delta) noexcept {
        if(!started_||!host||!session_)return;
        sdk::Context c(host);
        const bool valid_tick=std::isfinite(delta)&&std::abs(delta-fixed_tick)<=0.000001;
        if(valid_tick){commerce_.begin_tick();++world_ticks_;}
        const auto now=std::chrono::steady_clock::now();
        // Input watchdog only (never a simulation clock). After a silent host
        // pause/stall, discard held input/charge rather than synthesize release.
        const bool gap=now-last_update_>std::chrono::seconds(1);last_update_=now;
        if(pause_pending_||gap){pause_pending_=false;cancel(host,c);return;}
        if(!window_focus_||!valid_tick){
            cancel(host,c);if(window_focus_&&!reported_bad_tick_){c.log(sdk::LogLevel::warning,"Palmetto: non-fixed gameplay update blocked.");reported_bad_tick_=true;}return;
        }
        reported_bad_tick_=false;
        sdk::EntitySnapshot actor{},vehicle{};sdk::VehicleSnapshot v{};
        if(!read_spatial(c,ids_->actor,actor)){cancel(host,c);return;}
        bool candidate=read_spatial(c,ids_->vehicle,vehicle)&&vehicle.region==actor.region&&c.read_vehicle(ids_->vehicle,v)==sdk::Result::success&&v.size>=sizeof(v);
        if(candidate){const auto anchor=rotated(vehicle.rotation,spec_.seat_anchor);candidate=std::hypot(vehicle.position[0]+anchor.x-actor.position[0],vehicle.position[1]+anchor.y-actor.position[1],vehicle.position[2]+anchor.z-actor.position[2])<=spec_.mount_reach;}
        auto obs=vice_bridge::observe(c,ids_->actor,candidate);
        if(!usable(obs.game)||(obs.game.attached&&!vice_bridge::equal(obs.carrier,ids_->vehicle))){cancel(host,c);return;}
        auto k=keyboard_.consume(obs.game.attached,true);PadIntent p{};
        // An explicit external fixture/provider owns the one sample when
        // configured. The normal module instead subscribes to the VICE
        // shared native provider; never poll both in the same update.
        p=pad_.step(provider_?provider_():native_pad_.read(host),window_focus_,obs.game.attached,true);
        if(p.actions.device_lost||(!p.pad_ready&&prior_pad_)){cancel(host,c);return;}
        prior_pad_=p.pad_ready;
        // rig40: an attached but idle controller must not steal keyboard movement.
        const bool pad_active=prior_pad_&&p.physical_activity;
        auto actions=pad_active?p.actions:k.actions;
        if(pad_active&&magnitude(actions.movement.move)==0&&magnitude(k.actions.movement.move)>0){actions.movement.move=k.actions.movement.move;actions.movement.analog_control=false;actions.movement.jog=k.actions.movement.jog;actions.movement.sprint=k.actions.movement.sprint;actions.movement.explicit_pace=k.actions.movement.explicit_pace;}
#if PALMETTO_HAS_STANDARD_CAMERA
        bool std_cam_changed=false;
        if(std_camera_ready_){
            sdk::EntitySnapshot cam_view{},cam_car{};
            const bool have_cam_view=read_spatial(c,ids_->camera,cam_view);
            const bool have_cam_car=obs.game.attached&&read_spatial(c,obs.carrier,cam_car);
            if(have_cam_view){
                std_camera_.sync_seat(cam_view,actor,have_cam_car?&cam_car:nullptr);
                const bool cam_owner=prior_pad_&&p.radio_owns_input;
                std_cam_changed=actions.movement.camera_pressed&&std_camera_.cycle(cam_owner);
                actions.movement.camera_pressed=false;
                const auto local_mv=actions.movement.move;
                std_camera_.advance({local_mv.x,local_mv.z},{prior_pad_?p.look.x:0.F,prior_pad_?p.look.z:0.F},
                    {obs.game.measured_velocity.x,obs.game.measured_velocity.z},have_cam_car?&cam_car:nullptr,
                    prior_pad_&&p.look_back,cam_owner,window_focus_,static_cast<float>(fixed_tick));
                yaw_=std_camera_.heading();
                actions.movement.move=world_move(local_mv,std_camera_.movement_basis());
            }else{
                actions.movement.move=world_move(actions.movement.move,yaw_);
            }
        }else
#endif
        {
            if(prior_pad_&&!p.radio_owns_input){yaw_=wrap_angle(yaw_+p.look.x*0.025F);pitch_=std::clamp(pitch_+p.look.z*0.02F,-0.7F,0.7F);}
            actions.movement.move=world_move(actions.movement.move,yaw_);
        }
        FocusCandidates candidates{};NpcOverlaps overlaps{};
        bool interactions_now=interactions_enabled_;
        if(interactions_now&&spec_.interaction){sdk::CharacterSnapshot current{};interactions_now=c.read_character(ids_->actor,current)==sdk::Result::success&&matches_capsule(current,spec_.interaction->actor);}
        if(!interactions_enabled_)actions.focus_held=false;
        if(!interactions_now)actions.b_pressed=false;

        std::array<std::optional<sdk::EntitySnapshot>,8> actual_npc{};
        for(unsigned n=0;n<npc_.size();++n)if(npc_[n]){
            (void)npc_[n]->step();sdk::EntitySnapshot e{};
            if(!interactions_now||!read_spatial(c,ids_->npcs[n],e)||e.region!=actor.region){
                // Lost current calibration/spatial evidence cannot leave a
                // prior comic movement request active. Never control dummies
                // in the explicit movement-only stage or a mounted dummy.
                if(interactions_enabled_)neutral_owned_dummy(c,ids_->npcs[n]);
                continue;
            }
            if(spec_.interaction){
                sdk::CharacterSnapshot observed{};sdk::CharacterAttachmentSnapshot attached{};
                // Do not retain a prior reaction movement request when a
                // currently owned unattached game dummy loses valid support.
                if(c.read_character_attachment(ids_->npcs[n],attached)!=sdk::Result::success||
                   attached.size<sizeof(attached)||attached.attached!=0)continue;
                if(c.read_character(ids_->npcs[n],observed)!=sdk::Result::success||!matches_capsule(observed,spec_.interaction->npcs[n])||
                   observed.ground_state!=sdk::CharacterGroundState::grounded){
                    (void)c.control_character(ids_->npcs[n],{},0);continue;
                }
            }
            actual_npc[n]=e;
            const Planar relative{static_cast<float>(e.position[0]-actor.position[0]),static_cast<float>(e.position[2]-actor.position[2])};
            const bool visible=line_of_sight(c,actor,e);
            candidates[n]={n+1,relative,!arcade_assist_||std::abs(e.position[1]-actor.position[1])<arcade_vertical,visible};
            // Fictional visual calibration of exact authored neutral dummy
            // geometry, otherwise exact neutral-only synthetic bubble.
            // No physical mesh-hit/contact claim; use current model-facing
            // readback, not camera assist or a request that hasn't been applied.
            const bool overlapping=spec_.interaction?
                (arcade_assist_?actual_arcade_proximity(actor,e,spec_.model_forward_yaw_offset,visible,settled(obs.game)):
                actual_game_dummy_window(actor,e,spec_.interaction->window,interaction_radius_,interaction_vertical_,
                    spec_.model_forward_yaw_offset,visible,settled(obs.game))):
                visible&&magnitude(relative)<=interaction_radius_&&std::abs(e.position[1]-actor.position[1])<interaction_vertical_;
            overlaps[n]={n+1,overlapping,npc_[n]->accepts_reaction()};
        }
        // rig40: fresh ordinary X (keyboard X or controller X) alone hops.
        // Space is sprint on foot unless focus is held. Commerce keeps X while enabled.
        {
            const bool x_available=pad_active?p.use_x_available:true;
            const bool selected_x=pad_active?p.x_pressed:k.x_pressed;
            const bool x_held=k.use_x_held||(prior_pad_&&p.use_x_held);
            const bool new_physical=x_held&&!x_physical_latched_;
            if(!x_held)x_action_admitted_=false;
            else if(new_physical)x_action_admitted_=x_available&&selected_x;
            x_physical_latched_=x_held;
            const bool x_pressed=new_physical&&x_action_admitted_;
            const auto x_route=commerce_.preflight_x(c,host,actor,obs.game,actions,x_available,signature_.competing());
            if(x_pressed&&!obs.game.attached&&x_route==CommercePort::XDisposition::ordinary)actions.movement.hop_pressed=true;
            if(x_pressed&&signature_.competing())signature_.cancel_input();
        }
        auto out=session_->step(actions,obs.game,view_forward(yaw_),candidates,overlaps);
#if PALMETTO_HAS_STANDARD_CAMERA
        if(std_camera_ready_){
            out.movement.camera=std_camera_.first_person()?CameraMode::first_person:CameraMode::third_person;
            out.movement.camera_changed=std_cam_changed;
        }
#endif
        if(signature_.available()){
            const bool modal=(prior_pad_&&p.radio_owns_input)||out.charging||out.strike.lock_motion;
            if(prior_pad_&&!provider_){
#if PALMETTO_HAS_STICK_CHORD
                const auto& trusted=native_pad_.trusted_snapshot();
                if(trusted){
                    const auto us=std::chrono::duration_cast<std::chrono::microseconds>(now.time_since_epoch()).count();
                    if(us>=0)signature_.step(*trusted,static_cast<std::uint64_t>(us),p.pad_ready&&window_focus_,modal,obs.game,actions,out);
                    else signature_.cancel_input();
                }else signature_.cancel_input();
#endif
            }else if(!prior_pad_){
                signature_.step_keyboard(k.signature_held,modal,obs.game,actions,out);
            }
        }
        commerce_.observe_use(c,host,actor,obs.game,out,actions,prior_pad_?p.use_x_available:true,
            prior_pad_?p.use_x_held:k.use_x_held,prior_pad_&&p.radio_owns_input);
        commerce_.boost_movement(out.movement,obs.game,!out.focus.held&&!out.charging&&!out.strike.lock_motion);
        if(out.strike.reaction)commerce_.boost_comic(*out.strike.reaction);
        if(!arcade_assist_&&out.focus.target){
            const auto target_yaw=std::atan2(out.focus.relative.x,out.focus.relative.z);
#if PALMETTO_HAS_STANDARD_CAMERA
            if(std_camera_ready_){std_camera_.focus_toward(target_yaw,0.04F);yaw_=std_camera_.heading();}
            else
#endif
            yaw_=wrap_angle(yaw_+std::clamp(wrap_angle(target_yaw-yaw_),-0.04F,0.04F));
        }
        [[maybe_unused]] const auto motion_receipt=vice_bridge::apply(c,obs,out.movement,vehicle_binding());
        if(!obs.game.attached&&out.movement.mount==MountIntent::none){
            const Planar facing=out.focus.target?out.focus.relative:out.movement.desired;
            if(magnitude(facing)>0.15F){
                const float heading=std::atan2(facing.x,facing.z)+spec_.model_forward_yaw_offset;
                (void)c.set_character_facing(obs.actor,{0,std::sin(heading*.5F),0,std::cos(heading*.5F)});
            }
        }
        if(vice_bridge::route_existing_vehicle_controls(obs,out.movement)){
            auto drive=ControllerDrive{k.throttle,k.steering,k.brake};
            [[maybe_unused]] bool drive_observed=true;
            if(prior_pad_){
                if(p.shared_native){
                    const bool current=c.read_vehicle(obs.carrier,v)==sdk::Result::success&&v.size>=sizeof(v);
                    drive_observed=current&&std::isfinite(v.forward_speed);
                    drive=current?controller_drive(p,v.forward_speed):ControllerDrive{};
                }else drive={p.throttle,p.steering,p.brake};
            }
            bool handled_by_private_stage=false;
#if PALMETTO_HAS_PRIVATE_STAGE && defined(PALMETTO_PRIVATE_STAGE_VEHICLE_V1)
            {
                PrivateVehicleInput pin{};
                pin.vehicle=obs.carrier;pin.actor=obs.actor;pin.camera=ids_->camera;
                pin.world_ticks=world_ticks_;pin.dt=fixed_tick;
                pin.forward_pedal=std::max(0.0F,drive.throttle);
                pin.reverse_pedal=std::max(0.0F,-drive.throttle);
                pin.brake_pedal=std::clamp(drive.brake,0.0F,1.0F);
                pin.steer=drive.steering;
                pin.handbrake=prior_pad_?p.handbrake:k.handbrake;
                pin.service_brake=(drive.brake>0.05F)&&!pin.handbrake;
                pin.toggle_lamps=prior_pad_?p.lamp_pressed:k.toggle_lamps;
                pin.focused=window_focus_;pin.seated=true;
#if PALMETTO_HAS_STANDARD_CAMERA
                pin.first_person=std_camera_ready_&&std_camera_.first_person();
#endif
                pin.looking_back=prior_pad_&&p.look_back;
                sdk::DeveloperVehicleTelemetry hud_pkt{};
                bool has_hud=false;
                handled_by_private_stage=palmetto_private_stage_drive(c,pin,&hud_pkt,&has_hud);
                if(handled_by_private_stage&&spec_.enable_drivetrain_hud&&has_hud){
                    (void)c.publish_developer_vehicle_hud(hud_pkt);
                }
            }
#endif
            if(!handled_by_private_stage){
                float cmd_throttle=drive.throttle,cmd_brake=drive.brake;
#if PALMETTO_HAS_MOTOR_DRIVETRAIN
                if(spec_.enable_drivetrain_hud&&drivetrain_.configured()&&drive_observed&&
                   c.read_vehicle(obs.carrier,v)==sdk::Result::success&&v.size>=sizeof(v)){
                    const float fwd=std::max(0.0F,drive.throttle);
                    const float rev=std::max(0.0F,-drive.throttle);
                    const bool hb=prior_pad_?p.handbrake:k.handbrake;
                    const bool svc_brake=(drive.brake>0.05F)&&!hb;
                    const auto linked=drivetrain_.step(v,fwd,rev,hb,drive.throttle,drive.brake,svc_brake,true,fixed_tick);
                    if(linked.valid){
                        cmd_throttle=linked.throttle;
                        cmd_brake=linked.brake;
                        drivetrain_.publish_hud(c,obs.actor,obs.carrier,world_ticks_,linked);
                    }
                }
#endif
                const auto accepted=c.control_vehicle(obs.carrier,cmd_throttle,drive.steering,cmd_brake);
#if defined(VICE_GAME_SDK_VEHICLE_LAMP_DRIVER_V1)
                if(accepted==sdk::Result::success&&drive_observed){
                    // An accepted emergency stop without telemetry is not a gear change.
                    // LT has already resolved to service braking or reverse. No pedal
                    // in an established gear must not switch off reversing lights.
                    const auto gear=drive.throttle<0?std::optional{true}:drive.throttle>0?std::optional{false}:std::nullopt;
                    (void)lamps_.apply(c,obs.carrier,prior_pad_?p.lamp_pressed:k.toggle_lamps,gear,drive.brake>0);
                    drove_lamps_=true;
                }
#else
                (void)accepted;
#endif
            }
        }
#if PALMETTO_HAS_PRIVATE_STAGE && defined(PALMETTO_PRIVATE_STAGE_VEHICLE_V1)
        else {
            PrivateVehicleInput pin{};
            pin.vehicle=ids_->vehicle;pin.actor=ids_->actor;pin.camera=ids_->camera;
            pin.world_ticks=world_ticks_;pin.dt=fixed_tick;
            pin.focused=window_focus_;pin.seated=false;
            (void)palmetto_private_stage_drive(c,pin,nullptr,nullptr);
        }
#endif
#if defined(VICE_GAME_SDK_VEHICLE_LAMP_DRIVER_V1)
        if(drove_lamps_&&!obs.game.attached){lamps_.release(c,ids_->vehicle);drove_lamps_=false;}
#endif
        if(!obs.game.attached){drivetrain_.clear_hud(c);}
        [[maybe_unused]] bool accepted_reaction=false;
        if(out.strike.reaction){
            const auto n=out.strike.reaction->target;
            if(n>=1&&n<=npc_.size()&&npc_[n-1]){
                accepted_reaction=npc_[n-1]->apply(*out.strike.reaction);
                if(accepted_reaction)commerce_.accepted(*out.strike.reaction,npc_[n-1]->phase());
            }
        }
        for(unsigned n=0;n<npc_.size();++n)if(npc_[n])
            commerce_.observe_pose(c,ids_->npcs[n],n,npc_[n]->phase(),actual_npc[n].has_value());
        commerce_.finish();
#if defined(PALMETTO_SYNTHETIC_SMOKE_OBSERVER)
        // Optional isolated neutral smoke hook supplied externally. No production
        // observer, path, file I/O, or private scene data is committed or staged.
        std::array<NpcReactionPhase,8> phases{};
        for(unsigned n=0;n<npc_.size();++n)if(npc_[n])phases[n]=npc_[n]->phase();
        static_assert(noexcept(palmetto_observe_synthetic_tick(out,motion_receipt,phases,accepted_reaction)));
        palmetto_observe_synthetic_tick(out,motion_receipt,phases,accepted_reaction);
#endif
        for(unsigned n=0;n<npc_.size();++n)if(npc_[n]&&actual_npc[n]){
            const auto state=npc_[n]->phase();if(state==NpcReactionPhase::normal)continue;
            // Game-only comic movement cue; still uses VICE collision/character solver.
            Planar movement{};
            if(state==NpcReactionPhase::flee||state==NpcReactionPhase::comic_recoil){
                const Planar away{static_cast<float>(actual_npc[n]->position[0]-actor.position[0]),static_cast<float>(actual_npc[n]->position[2]-actor.position[2])};
                const auto unit=limited(away,1);const float pace=state==NpcReactionPhase::comic_recoil?1.0F+npc_[n]->reaction_strength():1.2F;
                movement={unit.x*pace,unit.z*pace};
            }
            (void)c.control_character(ids_->npcs[n],{movement.x,0,movement.z},0);
        }
        if(rig_){
            const bool sig_playing=signature_.present(c,obs);
            bool mixed=sig_playing;
            if(!sig_playing&&out.charging){auto r=animation_.apply_charge_mix(c,obs,rig_->charge_blend(spec_.reviewed_static_charge_pair),out.charge_fraction);mixed=r.attempted&&r.result==sdk::Result::success;}
            if(!mixed)(void)animation_.apply(c,obs,out.movement.cue,rig_->select(out.movement.cue,out.movement.gait_weight,out.strike.strength));
        }
        // After mutation, refresh attachment and actor before changing camera/radio.
        auto fresh=vice_bridge::observe(c,ids_->actor,candidate);sdk::EntitySnapshot fresh_actor{};
        if(usable(fresh.game)&&(!fresh.game.attached||vice_bridge::equal(fresh.carrier,ids_->vehicle))&&
           read_spatial(c,ids_->actor,fresh_actor)){
            auto camera_intent=out.movement;camera_intent.anchor=fresh.game.attached?CameraAnchor::carrier:CameraAnchor::character;
#if PALMETTO_HAS_STANDARD_CAMERA
            if(std_camera_ready_){
                sdk::EntitySnapshot fresh_view{},fresh_car{};
                const bool have_v=read_spatial(c,ids_->camera,fresh_view);
                const bool have_c=fresh.game.attached&&read_spatial(c,fresh.carrier,fresh_car);
                if(have_v){
                    const sdk::gameplay::FirstPersonAnchors anchors{spec_.actor_eye_height,spec_.cabin_eye,spec_.model_forward_yaw_offset};
                    (void)std_camera_.apply(c,ids_->camera,fresh.actor,fresh_view,fresh_actor,have_c?&fresh_car:nullptr,anchors,static_cast<float>(fixed_tick),spec_.require_camera_collision);
                }else camera(c,fresh,camera_intent,fresh_actor);
            }else
#endif
            camera(c,fresh,camera_intent,fresh_actor);
#if PALMETTO_HAS_PRIVATE_STAGE
            palmetto_private_stage_tick(c,ids_->vehicle);
#endif
            radio_.update(host,fresh.game.attached,p,prior_pad_?KeyboardIntent{}:k);
            if(!radio_.enabled()&&vice_bridge::present(ids_->radio_probe))(void)vice_bridge::observe_existing_radio(c,ids_->radio_probe);
        }else cancel(host,c); // no camera/radio admission for an unrelated carrier
        if(out.hint!=last_hint_){last_hint_=out.hint;c.log(sdk::LogLevel::info,hint(out.hint));}
    }
    void frame(sdk::Frame& f) noexcept {
        if(f.size<offsetof(sdk::Frame,clear_color)+sizeof(sdk::Color))return;
        f.clear_color={0.07F,0.10F,0.14F,1};
        // Frame callback is read-only. A long silent fixed-tick gap marks input
        // for cancellation at next writable update; no engine time is changed.
        if(started_&&std::chrono::steady_clock::now()-last_update_>std::chrono::seconds(1))pause_pending_=true;
    }
    void stop(const sdk::HostApi*) noexcept {
        // VICE GameModuleLifecycle::stop callback is read-only. Do not issue
        // control writes here. The writable cancel path and host teardown own them.
        if(session_)session_->cancel_input();
#if defined(VICE_GAME_SDK_VEHICLE_LAMP_DRIVER_V1)
        lamps_.forget();drove_lamps_=false;
#endif
        keyboard_.reset(false);(void)pad_.step({},false,false,false);prior_pad_=false;
#if PALMETTO_HAS_PRIVATE_STAGE && defined(PALMETTO_PRIVATE_STAGE_VEHICLE_V1)
        palmetto_private_stage_stop();
#endif
        signature_.cancel_input();drivetrain_.reset();native_pad_.reset_session();radio_.release_after_stop();commerce_.stop();started_=false;session_.reset();rig_.reset();
    }
};
} // namespace palmetto
