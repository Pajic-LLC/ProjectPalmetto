// Compose Palmetto's reviewed map-art material overlay into a *separate* playable world.
#include <vice/world/snapshot_file.hpp>
#include <algorithm>
#include <filesystem>
#include <cstdio>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
namespace w = vice::world;
namespace fs = std::filesystem;
using World = w::WorldSnapshot;
using Entity = w::SnapshotEntity;
using Ref = w::ResourceReference;
using IDs = std::set<std::string>;

static void expect(bool ok, const std::string& why) { if (!ok) throw std::runtime_error(why); }
static auto bytes(const World& s) {
    auto r = w::encode_world_snapshot(s);
    expect(bool(r), "world encode: " + r.diagnostics);
    return r.bytes;
}
[[maybe_unused]] static World load(const fs::path& p) {
    auto r = w::load_world_snapshot(p);
    expect(bool(r), "world load: " + r.diagnostics);
    return std::move(*r.snapshot);
}
static auto row_index(const World& s) {
    std::map<std::string,std::size_t> result;
    for (std::size_t i=0; i<s.entities.size(); ++i)
        expect(result.emplace(s.entities[i].persistent_id.to_string(), i).second,"duplicate entity");
    return result;
}
static IDs declared(const World& s) {
    IDs result;
    for (const auto& r:s.resources) expect(result.insert(r.value.to_string()).second,"duplicate resource");
    return result;
}
static auto ref_at(const Entity& e,w::ResourceRole role) -> std::optional<std::size_t> {
    std::optional<std::size_t> result;
    for (std::size_t i=0;i<e.resource_references.size();++i) {
        if(e.resource_references[i].role != role) continue;
        expect(!result.has_value(),"duplicate render role"); result=i;
    }
    return result;
}
static std::string resource(const Ref& r) { return r.resource.value.to_string(); }
struct Result { World world; std::size_t bindings, new_visuals, added_declarations; };
static Result compose(const World& before,const World& after,const World& owner) {
    auto proof = before, out = owner;
    auto old_rows=row_index(before), new_rows=row_index(after), live_rows=row_index(owner);
    auto old_res=declared(before), new_res=declared(after), live_res=declared(owner);
    IDs added, used_added, replaced, new_ids;
    for(const auto& r:after.resources) {
        auto id=r.value.to_string();
        if(old_res.contains(id)) continue;
        expect(!live_res.contains(id),"new declaration conflicts with live source "+id);
        added.insert(id); out.resources.push_back(r);
    }
    std::map<std::string,w::ResourceId> saved_materials;
    for(const auto& [id,i]:old_rows) {
        expect(new_rows.contains(id),"authored source deletes old entity "+id);
        const auto& a=before.entities[i];
        const auto& b=after.entities[new_rows.at(id)];
        if(a.resource_references==b.resource_references) continue;
        const auto m=ref_at(a,w::ResourceRole::render_material), g=ref_at(a,w::ResourceRole::render_mesh);
        expect(m && g && a.resource_references.size()==2 && b.resource_references.size()==2,
               "not an isolated static material edit "+id);
        expect(ref_at(b,w::ResourceRole::render_material)==m && b.resource_references[*g]==a.resource_references[*g],
               "authored mesh or reference order changed "+id);
        const auto& oldmat=a.resource_references[*m];
        const auto& newmat=b.resource_references[*m];
        expect(old_res.contains(resource(oldmat)) && added.contains(resource(newmat)) &&
               oldmat.resource!=newmat.resource,"wrong replacement material namespace "+id);
        expect(live_rows.contains(id),"expected art entity missing from live source "+id);
        auto& live=out.entities[live_rows.at(id)];
        const auto lm=ref_at(live,w::ResourceRole::render_material), lg=ref_at(live,w::ResourceRole::render_mesh);
        expect(lm && lg && live.resource_references[*lm]==oldmat && live.resource_references[*lg]==a.resource_references[*g],
               "live render binding differs from reviewed preimage "+id);
        // Only the render material changes. All live transforms, collision and payloads survive.
        saved_materials.emplace(id,live.resource_references[*lm].resource);
        live.resource_references[*lm].resource=newmat.resource;
        proof.entities[i].resource_references[*m].resource=newmat.resource;
        replaced.insert(resource(oldmat)); used_added.insert(resource(newmat));
    }
    for(const auto& b:after.entities) {
        auto id=b.persistent_id.to_string(); if(old_rows.contains(id))continue;
        expect(!live_rows.contains(id),"new art entity conflicts with live source "+id);
        const auto m=ref_at(b,w::ResourceRole::render_material),g=ref_at(b,w::ResourceRole::render_mesh);
        expect(m && g && b.spatial_state && b.authored_transform && b.resource_references.size()==2,
               "expected a render-only visual addition "+id);
        Entity visual{}; visual.persistent_id=b.persistent_id; visual.spatial_state=b.spatial_state;
        visual.authored_transform=b.authored_transform; visual.resource_references=b.resource_references;
        for(const auto& ref:visual.resource_references) {
            expect(added.contains(resource(ref)),"visual references existing or unknown resource "+id);
            used_added.insert(resource(ref));
        }
        new_ids.insert(id); proof.entities.push_back(visual); out.entities.push_back(visual);
    }
    expect(saved_materials.size()==379 && new_ids.size()==1 && added.size()==4 && replaced.size()==2 && used_added==added,
           "unexpected scope; expected 379 material bindings, one visual and four declarations");
    IDs retired;
    for(const auto& id:old_res)if(!new_res.contains(id))retired.insert(id);
    expect(retired==replaced,"authored source removed unrelated declaration");
    proof.resources=after.resources;
    expect(bytes(proof)==bytes(after),"authored delta also changes something outside the approved art scope");
    // Never remove owner-side declarations; game modules may look them up by stable ID.
    // Independently reverse the result and byte-compare *all* canonical owner data.
    auto undo=out;
    std::erase_if(undo.entities,[&](const auto& e){return new_ids.contains(e.persistent_id.to_string());});
    std::erase_if(undo.resources,[&](const auto& r){return added.contains(r.value.to_string());});
    for(auto& e:undo.entities)if(auto it=saved_materials.find(e.persistent_id.to_string());it!=saved_materials.end())
        e.resource_references[*ref_at(e,w::ResourceRole::render_material)].resource=it->second;
    expect(bytes(undo)==bytes(owner),"inverse does not reproduce the entire live world");
    return {std::move(out),saved_materials.size(),new_ids.size(),added.size()};
}
#ifndef PALMETTO_OVERLAY_TEST
int main(int argc,char** argv) try {
    expect(argc==5,"usage: stage09_overlay before.vworldc after.vworldc live.vworldc fresh-output.vworldc");
    auto result=compose(load(argv[1]),load(argv[2]),load(argv[3]));
    auto data=bytes(result.world);
    // Exclusive creation rejects existing files, symlinks and input aliases.
    auto* f=std::fopen(argv[4],"wbx");
    expect(f != nullptr,"output must be a fresh file in an existing staging directory");
    const auto written=std::fwrite(data.data(),1,data.size(),f);
    const int closed=std::fclose(f);
    expect(written==data.size() && closed==0 && bytes(load(argv[4]))==data,"output write/readback failed; discard the staging candidate");
    std::cout<<"PASS: "<<result.bindings<<" live material bindings, "<<result.new_visuals
        <<" render-only visual, "<<result.added_declarations<<" new resources; inverse exact; cooked-world readback exact.\n";
    return 0;
} catch(const std::exception& e) { std::cerr<<"HOLD: "<<e.what()<<"\n";return 2; }
#endif
