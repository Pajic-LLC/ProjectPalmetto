#define PALMETTO_OVERLAY_TEST
#include "stage09_overlay.cpp"
static w::PersistentId id(unsigned n) {
    w::PersistentId::Bytes b{}; b[0]=0x91; b[14]=static_cast<std::uint8_t>(n>>8);
    b[15]=static_cast<std::uint8_t>(n); return w::PersistentId{b};
}
static Entity make_row(unsigned i,unsigned mesh,unsigned mat) {
    Entity e{}; e.persistent_id=id(i); e.authored_transform=w::AuthoredTransform{};
    e.spatial_state=w::SpatialState{{3,0,4},w::RegionId{1}};
    e.resource_references={{w::ResourceRole::render_mesh,{id(mesh)}},{w::ResourceRole::render_material,{id(mat)}}};
    return e;
}
int main() try {
    World old{},next{},live{};
    w::RegionDesc region{}; region.id={1}; region.simulation_island={10}; old.regions.push_back(region);
    for(unsigned i:{1,2,3})old.resources.push_back({id(i)});
    for(unsigned i=0;i<379;++i)old.entities.push_back(make_row(i+100,1,2+i%2));
    next=old; next.resources={{id(1)},{id(4)},{id(5)},{id(6)},{id(7)}};
    for(unsigned i=0;i<379;++i)next.entities[i].resource_references[1].resource={id(4+i%2)};
    next.entities.push_back(make_row(999,6,7));
    live=old; live.entities.push_back(make_row(1000,1,3));
    live.entities[0].spatial_state->global_position.x=19.0;
    auto r=compose(old,next,live);
    expect(r.bindings==379 && r.world.resources.size()==7 && r.world.entities.size()==381,"combined counts");
    expect(r.world.entities[0].spatial_state==live.entities[0].spatial_state,"preserve live positioning");
    expect(r.world.entities[379].resource_references==live.entities.back().resource_references,"keep game-only render binding");
    const auto reject=[&](World n,World o){bool caught=false;try{(void)compose(old,n,o);}catch(const std::exception&){caught=true;}expect(caught,"expected conflict");};
    auto v=live;v.entities[0].resource_references[1].resource={id(3)};reject(next,v);
    v=live;v.entities[1].resource_references[0].resource={id(2)};reject(next,v);
    v=live;v.entities.pop_back();v.entities.erase(v.entities.begin());reject(next,v);
    v=live;v.entities.push_back(make_row(999,1,3));reject(next,v);
    v=live;v.resources.push_back({id(7)});reject(next,v);
    auto n=next;n.entities[0].spatial_state->global_position.x=1;reject(n,live);
    n=next;n.entities.back().light=w::Light{};reject(n,live);
    n=next;n.entities[1].resource_references[1].resource={id(3)};reject(n,live);
    reject(next,r.world);
    std::cout<<"PASS owner-only state and nine fail-closed conflicts\n";return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<"\n";return 2; }
