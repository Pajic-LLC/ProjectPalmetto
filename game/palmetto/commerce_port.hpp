#pragma once
#include "scene_roles.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <atomic>

namespace palmetto {
// Game-side state/observation router. This is not a renderer, physics,
// asset-instantiation implementation, or an extension to VICE's binary ABI.
class CommercePort {
    struct BoundGarment {wardrobe::ItemId serial=0;sdk::EntityId proxy{};};
    CommerceSpec spec_{};
    std::optional<wardrobe::Wardrobe> wardrobe_;
    red_roo::Session red_;
    std::array<std::array<sdk::EntityId,3>,8> proxies_{};
    std::array<BoundGarment,wardrobe::Wardrobe::item_capacity> bound_{};
    std::array<std::uint64_t,8> sequences_{},cue_requests_{},prior_cue_requests_{};
    CommerceEvidence evidence_{};
    bool evidence_verified_=false;
    sdk::EntityId vendor_{},surface_{};
    std::uint64_t frame_=0,last_generation_=0,activation_=0;
    bool enabled_=false,red_enabled_=false,open_=false,dispatched_=false,published_=false;
    ContextUseEdge edge_;
    UseTarget last_use_=UseTarget::none;
    PickupDomain last_domain_=PickupDomain::none;
    bool pickup_committed_=false,inventory_committed_=false;
    red_roo::Receipt transaction_{};

    static std::uint64_t new_activation() noexcept {
        // Process/module-local lifetime discriminator; not a persisted save ID.
        static std::atomic<std::uint64_t> next{1};
        auto value=next.load(std::memory_order_relaxed);
        while(value&&value<std::numeric_limits<std::uint64_t>::max())
            if(next.compare_exchange_weak(value,value+1,std::memory_order_relaxed))return value;
        return 0;
    }
    static bool valid_pose(const CostumePoseSpec& pose) noexcept {
        if(!pose.reviewed)return pose.name.empty()&&pose.duration==0&&pose.marker_begin==0&&pose.marker_end==0;
        return !pose.name.empty()&&pose.name.size()<=128&&pose.name.find('\0')==std::string_view::npos&&
            std::isfinite(pose.duration)&&std::isfinite(pose.marker_begin)&&std::isfinite(pose.marker_end)&&
            pose.duration>0&&pose.marker_begin>=0&&pose.marker_begin<pose.marker_end&&pose.marker_end<=pose.duration;
    }
    static bool observes_costume(sdk::Context& c,sdk::EntityId actor,const CostumePoseSpec& pose) noexcept {
        if(!pose.reviewed||!valid_pose(pose))return false;
        sdk::AnimationSnapshot a{};
        if(c.read_animation(actor,a)!=sdk::Result::success||a.size<sizeof(a)||a.clip!=pose.clip||a.playing!=1||a.looping!=0||
           !a.node_count||!a.part_count||!std::isfinite(a.time)||!std::isfinite(a.duration)||
           !std::isfinite(a.rate)||a.rate<=0||std::abs(a.duration-pose.duration)>=0.0001||
           a.time<pose.marker_begin||a.time>pose.marker_end)return false;
        const auto end=std::find(std::begin(a.clip_name),std::end(a.clip_name),'\0');
        return end!=std::end(a.clip_name)&&std::string_view(a.clip_name,static_cast<std::size_t>(end-a.clip_name))==pose.name;
    }
    static bool role_reserved(const SceneSpec& spec,const SceneRoles& roles,sdk::EntityId id) noexcept {
        for(auto r:{roles.project,roles.environment,roles.spawn,roles.actor,roles.camera,roles.vehicle,roles.radio_probe})
            if(vice_bridge::equal(id,r))return true;
        for(auto r:roles.npcs)if(vice_bridge::equal(id,r))return true;
        for(const auto& station:spec.own_radio){
            if(auto output=parse_uuid(station.output);output&&vice_bridge::equal(id,*output))return true;
            for(const auto& cue:station.cues)if(auto sound=parse_uuid(cue.entity);sound&&vice_bridge::equal(id,*sound))return true;
        }
        return false;
    }
    static std::optional<float> reachable(sdk::Context& c,const sdk::EntitySnapshot& actor,sdk::EntityId id) noexcept {
        sdk::EntitySnapshot object{};
        if(!read_spatial(c,id,object)||!actor.region||actor.region!=object.region)return std::nullopt;
        const double ground=std::hypot(object.position[0]-actor.position[0],object.position[1]-actor.position[1],object.position[2]-actor.position[2]);
        if(!std::isfinite(ground)||ground>red_roo::vending_reach)return std::nullopt;
        sdk::SolidRayQuery q{};q.region=actor.region;q.excluded=actor.id;
        q.origin[0]=actor.position[0];q.origin[1]=actor.position[1]+0.75;q.origin[2]=actor.position[2];
        const double dx=object.position[0]-q.origin[0],dy=object.position[1]-q.origin[1],dz=object.position[2]-q.origin[2];
        const double distance=std::hypot(dx,dy,dz);
        if(!(distance>0.01&&distance<=3))return std::nullopt;
        q.direction={static_cast<float>(dx/distance),static_cast<float>(dy/distance),static_cast<float>(dz/distance)};
        q.max_distance=static_cast<float>(distance);sdk::SolidRaySnapshot hit{};
        if(c.raycast_solid(q,hit)!=sdk::Result::success||hit.size<sizeof(hit)||hit.hit>1||
           (hit.hit&&(!vice_bridge::equal(hit.entity,object.id)||!std::isfinite(hit.distance)||hit.distance<0||hit.distance>distance)))return std::nullopt;
        return static_cast<float>(ground);
    }
    [[nodiscard]] sdk::EntityId proxy_for(wardrobe::ItemRef ref) const noexcept {
        if(!ref.id||ref.scene!=spec_.generation)return {};
        for(const auto& x:bound_)if(x.serial==ref.id)return x.proxy;
        return {};
    }
    [[nodiscard]] CommerceSnapshot view() const noexcept {
        CommerceSnapshot s{};s.enabled=enabled_;s.red_roo_enabled=red_enabled_;s.presentation_verified=evidence_verified_;s.scene=spec_.generation;s.activation=activation_;s.frame=frame_;
        if(wardrobe_)s.items=wardrobe_->items();
        if(red_enabled_)s.drink=red_.snapshot();
        for(unsigned n=0;n<cue_requests_.size();++n)if(cue_requests_[n])s.costume_requests[n]={{spec_.generation,n+1,1},cue_requests_[n]};
        s.use=last_use_;s.pickup_domain=last_domain_;s.pickup_committed=pickup_committed_;
        s.inventory_committed=inventory_committed_;s.transaction=transaction_;return s;
    }
    void publish() noexcept {if(enabled_&&published_&&spec_.observer)spec_.observer(view());}
    void red_tick(const red_roo::Context& context={}) noexcept {
        if(red_enabled_)transaction_=red_.step(spec_.generation,frame_,context);
    }
public:
    [[nodiscard]] bool enabled() const noexcept {return enabled_;}
    [[nodiscard]] bool start(sdk::Context& c,const SceneSpec& scene,const SceneRoles& ids) noexcept {
        stop();
        if(!scene.commerce.enabled)return true;
        spec_=scene.commerce;
        if(scene.disable_interactions||!spec_.reviewed_roles||!spec_.generation||spec_.generation<=last_generation_||
           !spec_.evidence||!spec_.observer)return false;
        sdk::EntitySnapshot actor{};if(!read_spatial(c,ids.actor,actor)||!actor.region)return false;
        std::array<sdk::EntityId,26> taken{};unsigned count=0;
        const auto role=[&](std::string_view name,sdk::EntityId& out) noexcept {
            if(name.empty())return false;
            const auto id=parse_uuid(name);
            if(!id||count>=taken.size()||role_reserved(scene,ids,*id))return false;
            for(unsigned i=0;i<count;++i)if(vice_bridge::equal(*id,taken[i]))return false;
            sdk::EntitySnapshot actual{};
            if(!read_spatial(c,*id,actual)||actual.region!=actor.region||(actual.flags&4U))return false;
            taken[count++]=*id;out=*id;return true;
        };
        if(!spec_.vendor.empty()&&!role(spec_.vendor,vendor_))return false;
        if(!spec_.drop_surface.empty()&&!role(spec_.drop_surface,surface_))return false;
        wardrobe_.emplace(spec_.generation);
        if(!wardrobe_->begin_frame(1))return false; // registration only; first gameplay update is frame 2
        frame_=1;
        for(unsigned n=0;n<ids.npcs.size();++n){
            const auto& binding=spec_.npcs[n];const auto kit=binding.kit;
            const std::array use={kit.hat,kit.glasses,kit.shirt};
            if(!valid_pose(binding.exposed_pose)||(binding.exposed_pose.reviewed&&!kit.shirt))return false;
            for(unsigned kind=0;kind<use.size();++kind){
                if(use[kind]){
                    if(!vice_bridge::present(ids.npcs[n])||!role(binding.proxies[kind],proxies_[n][kind]))return false;
                }else if(!binding.proxies[kind].empty())return false;
            }
            if((kit.hat||kit.glasses||kit.shirt)&&
                !wardrobe_->register_actor({spec_.generation,n+1,1},kit))return false;
        }
        unsigned b=0;
        for(const auto& item:wardrobe_->items())if(item.location==wardrobe::Location::npc){
            const auto n=item.wearer.id;
            if(!n||n>proxies_.size()||b>=bound_.size())return false;
            const auto kind=static_cast<unsigned>(item.kind);
            if(kind>=3||!vice_bridge::present(proxies_[n-1][kind]))return false;
            bound_[b++]={item.ref.id,proxies_[n-1][kind]};
        }
        red_enabled_=vice_bridge::present(vendor_);
        if(!b&&!red_enabled_)return false; // empty optional catalogue never reports enabled
        if(red_enabled_&&!red_.begin_scene(spec_.generation))return false;
        activation_=new_activation();if(!activation_)return false;
        enabled_=true;return true;
    }
    void activate() noexcept {if(enabled_&&!published_){last_generation_=spec_.generation;published_=true;publish();}}
    void stop() noexcept {
        if(published_&&spec_.observer)spec_.observer(CommerceSnapshot{});
        edge_.cancel();wardrobe_.reset();red_=red_roo::Session{};spec_={};proxies_={};bound_={};sequences_={};
        vendor_={};surface_={};frame_=0;activation_=0;published_=false;cue_requests_={};prior_cue_requests_={};evidence_={};evidence_verified_=false;enabled_=red_enabled_=open_=dispatched_=false;
        last_use_=UseTarget::none;last_domain_=PickupDomain::none;pickup_committed_=inventory_committed_=false;transaction_={};
    }
    void begin_tick() noexcept {
        if(!enabled_||open_)return;
        if(frame_==std::numeric_limits<std::uint64_t>::max()||!wardrobe_->begin_frame(frame_+1)){stop();return;}
        ++frame_;open_=true;dispatched_=false;last_use_=UseTarget::none;last_domain_=PickupDomain::none;
        pickup_committed_=inventory_committed_=false;transaction_={};
        evidence_={};evidence_verified_=false;prior_cue_requests_=cue_requests_;
    }
    void cancel() noexcept {
        edge_.cancel();if(wardrobe_)wardrobe_->cancel_pending_costumes();cue_requests_={};prior_cue_requests_={};evidence_={};evidence_verified_=false;
        if(open_){if(!dispatched_)red_tick();open_=false;dispatched_=true;}
        last_use_=UseTarget::none;last_domain_=PickupDomain::none;pickup_committed_=inventory_committed_=false;transaction_={};publish();
    }
    enum class XDisposition : std::uint8_t {ordinary,commerce,blocked};
    // rig40 routing for the physical X edge: ordinary X hops, commerce X uses.
    [[nodiscard]] XDisposition preflight_x(sdk::Context& c,const sdk::HostApi* host,const sdk::EntitySnapshot& actor,
        const CharacterObservation& observed,const ContextActions& actions,bool x_available,bool competing) noexcept {
        const bool valid=actions.active&&actions.movement.focused&&x_available&&!actions.device_lost&&settled(observed)&&
            !actions.focus_held&&!actions.movement.interact_pressed&&!actions.movement.hop_pressed&&
            !actions.movement.kick_pressed&&!actions.a_pressed&&!actions.a_held&&!actions.b_pressed&&!competing;
        if(!enabled_)return valid?XDisposition::ordinary:XDisposition::blocked;
        if(!open_||dispatched_)return XDisposition::blocked;
        if(!valid)return XDisposition::blocked;
        CommerceEvidence proof{};
        const bool verified=spec_.evidence&&spec_.evidence(host,view(),proof)&&proof.scene==spec_.generation&&proof.activation==activation_&&proof.frame==frame_;
        if(!verified)return XDisposition::ordinary;
        if(proof.inventory_command!=WardrobeCommand::none)return XDisposition::blocked;
        wardrobe::PickupObservations options{};
        for(unsigned i=0;i<proof.garments.size();++i){
            const auto& x=proof.garments[i];const auto expected=proxy_for(x.item);
            if(!x.actually_presented||!vice_bridge::present(expected)||!vice_bridge::equal(x.proxy,expected))continue;
            unsigned duplicates=0;for(const auto& y:proof.garments)if(y.item.id==x.item.id&&y.item.scene==x.item.scene)++duplicates;
            if(duplicates!=1)continue;
            if(auto distance=reachable(c,actor,expected))options[i]={frame_,x.item,true,true,*distance};
        }
        const bool domain_valid=proof.pickup_domain==PickupDomain::none||proof.pickup_domain==PickupDomain::wardrobe;
        auto choice=domain_valid?wardrobe_->nearest(options):std::nullopt;
        if(proof.selected_garment.id){
            choice.reset();
            if(domain_valid){for(const auto& o:options)if(o.item==proof.selected_garment){
                wardrobe::PickupObservations exact{};exact[0]=o;choice=wardrobe_->nearest(exact);break;
            }}
        }
        const auto vendor_distance=red_enabled_&&proof.vendor_presented&&vice_bridge::equal(vendor_,proof.vendor)?reachable(c,actor,vendor_):std::nullopt;
        const auto drink=red_.snapshot();
        const bool purchase=vendor_distance.has_value()&&!drink.has_can;
        const bool consume=red_enabled_&&drink.has_can&&!drink.active();
        const bool motion=std::abs(observed.vertical_velocity)<=.15F&&magnitude(observed.measured_velocity)<=red_roo::transaction_speed_limit;
        if(!motion)return (purchase||consume)?XDisposition::blocked:XDisposition::ordinary;
        if(proof.pickup_domain==PickupDomain::pinna)return XDisposition::blocked;
        return (choice.has_value()||purchase||consume)?XDisposition::commerce:XDisposition::ordinary;
    }
    void observe_use(sdk::Context& c,const sdk::HostApi* host,const sdk::EntitySnapshot& actor,
        const CharacterObservation& observed,const ContextIntent& intent,const ContextActions& actions,
        bool x_available,bool x_held,bool competing) noexcept {
        if(!open_||dispatched_)return;
        dispatched_=true;
        const bool free=actions.active&&actions.movement.focused&&!actions.device_lost&&!observed.attached&&settled(observed)&&
            std::abs(observed.vertical_velocity)<=.15F&&magnitude(observed.measured_velocity)<=red_roo::transaction_speed_limit&&
            intent.movement.owner==ControlOwner::character&&intent.movement.mount==MountIntent::none&&intent.movement.jump_speed==0&&
            intent.hint==ContextHint::on_foot&&!intent.focus.held&&!intent.charging&&!intent.strike.lock_motion&&!competing&&
            !actions.a_pressed&&!actions.a_held&&!actions.b_pressed&&!actions.movement.interact_pressed;
        CommerceEvidence proof{};
        const bool verified=spec_.evidence&&spec_.evidence(host,view(),proof)&&proof.scene==spec_.generation&&proof.activation==activation_&&proof.frame==frame_;
        if(!verified)proof={};
        evidence_=proof;evidence_verified_=verified;
        wardrobe::PickupObservations options{};
        for(unsigned i=0;i<proof.garments.size();++i){
            const auto& x=proof.garments[i];const auto expected=proxy_for(x.item);
            if(!verified||!x.actually_presented||!vice_bridge::present(expected)||!vice_bridge::equal(x.proxy,expected))continue;
            unsigned duplicates=0;for(const auto& y:proof.garments)if(y.item.id==x.item.id&&y.item.scene==x.item.scene)++duplicates;
            if(duplicates!=1)continue;
            if(auto distance=reachable(c,actor,expected))
                options[i]={frame_,x.item,true,true,*distance};
        }
        // An explicit Pinna domain is reserved for a later separate adapter:
        // never fall through to clothing or vending when selected but absent.
        const bool domain_valid=proof.pickup_domain==PickupDomain::none||proof.pickup_domain==PickupDomain::wardrobe;
        auto choice=domain_valid?wardrobe_->nearest(options):std::nullopt;
        if(proof.selected_garment.id){
            choice.reset();
            if(domain_valid){for(const auto& o:options)if(o.item==proof.selected_garment){
                wardrobe::PickupObservations exact{};exact[0]=o;choice=wardrobe_->nearest(exact);break;
            }}
        }
        auto vendor_distance=verified&&red_enabled_&&proof.vendor_presented&&vice_bridge::equal(vendor_,proof.vendor)?reachable(c,actor,vendor_):std::nullopt;
        UseContext use{};use.active=actions.active;use.connected=x_available;use.window_focused=actions.movement.focused;
        use.on_foot=!observed.attached;use.free=free&&verified&&proof.inventory_command==WardrobeCommand::none;
        use.x_held=x_held;use.vehicle_requested=actions.movement.interact_pressed||intent.movement.mount!=MountIntent::none;
        use.pickup_available=choice.has_value();
        use.vending_purchase_available=vendor_distance.has_value()&&!red_.snapshot().has_can;
        use.red_roo_drink_available=red_enabled_&&red_.snapshot().has_can&&!red_.snapshot().active();
        use.selected=proof.selected;
        if(proof.pickup_domain!=PickupDomain::none||proof.selected_garment.id){
            if(use.selected!=UseTarget::none&&use.selected!=UseTarget::pickup)use.free=false;
            use.selected=UseTarget::pickup;
        }
        last_use_=edge_.step(use);
        red_roo::Context action{};action.character=observed;action.owner=intent.movement.owner;
        action.input_active=actions.active;action.focused=actions.movement.focused;action.device_lost=actions.device_lost;
        action.free_on_foot=free;action.mount_requested=use.vehicle_requested;
        if(last_use_==UseTarget::pickup&&choice){
            last_domain_=PickupDomain::wardrobe;
            if(auto d=reachable(c,actor,proxy_for(choice->item))){
                choice->distance=*d;pickup_committed_=wardrobe_->pickup(*choice);
            }
        }else if(last_use_==UseTarget::vending_purchase){
            action.grant=red_roo::Grant::purchase;
            if(vendor_distance)vendor_distance=reachable(c,actor,vendor_);
            if(vendor_distance)action.offer={1,true,true,true,*vendor_distance};
        }else if(last_use_==UseTarget::red_roo_drink)action.grant=red_roo::Grant::drink;
        // Explicit optional menu intent; never combines with a held X or any
        // existing focus/mount/radio/strike action, or invents a drop surface.
        if(verified&&free&&!x_held&&last_use_==UseTarget::none){
            switch(proof.inventory_command){
                case WardrobeCommand::equip:inventory_committed_=wardrobe_->equip(proof.inventory_item,frame_);break;
                case WardrobeCommand::unequip:inventory_committed_=wardrobe_->unequip(proof.inventory_item,frame_);break;
                case WardrobeCommand::drop:
                    if(proof.drop_surface_confirmed&&vice_bridge::present(surface_)&&vice_bridge::equal(surface_,proof.drop_surface)&&reachable(c,actor,surface_))
                        inventory_committed_=wardrobe_->drop(proof.inventory_item,frame_,true);
                    break;
                case WardrobeCommand::none:break;
            }
        }
        red_tick(action);
    }
    void boost_movement(MovementIntent& intent,const CharacterObservation& obs,bool allowed) const noexcept {
        if(red_enabled_&&open_&&dispatched_)
            if(const auto scaled=red_.movement(intent,Parameters{},obs,allowed))intent=*scaled;
    }
    void boost_comic(ReactionEvent& reaction) const noexcept {
        if(red_enabled_&&open_&&dispatched_)
            if(const auto scaled=red_.comic_reaction(reaction))reaction=*scaled;
    }
    void accepted(const ReactionEvent& event,NpcReactionPhase phase) noexcept {
        if(!open_||!wardrobe_||!event.target||event.target>sequences_.size())return;
        const auto n=event.target-1;
        const auto batch=wardrobe_->on_reaction({frame_,{spec_.generation,event.target,1},event,phase,true});
        if(batch.applied){
            sequences_[n]=event.sequence;
            cue_requests_[n]=event.style==ReactionStyle::kick_comic_recoil?event.sequence:0;
        }
    }
    void observe_pose(sdk::Context& c,sdk::EntityId npc,unsigned n,NpcReactionPhase phase,bool actual_available) noexcept {
        if(!open_||!wardrobe_||n>=sequences_.size()||!sequences_[n])return;
        if(!actual_available){cue_requests_[n]=0;return;}
        const wardrobe::ActorRef ref{spec_.generation,n+1,1};
        // The visual adapter must attest the exact previously accepted
        // sequence, plus actual current authored animation readback. A cue
        // guessed before this tick's acceptance cannot expose the shirt.
        unsigned matches=0;bool presentation=false;
        if(evidence_verified_&&prior_cue_requests_[n]&&prior_cue_requests_[n]==sequences_[n])
            for(const auto& proof:evidence_.costume_cues)if(proof.actor==ref){
                ++matches;presentation=proof.reaction_sequence==sequences_[n]&&proof.actually_exposed;
            }
        const bool shown=phase==NpcReactionPhase::comic_recoil&&matches==1&&presentation&&
            observes_costume(c,npc,spec_.npcs[n].exposed_pose);
        const auto result=wardrobe_->observe_costume({frame_,ref,sequences_[n],phase,shown});
        if(phase!=NpcReactionPhase::comic_recoil||result.applied)cue_requests_[n]=0;
    }
    void finish() noexcept {
        if(!open_)return;
        if(!dispatched_)red_tick();
        open_=false;publish();
    }
};
} // namespace palmetto
