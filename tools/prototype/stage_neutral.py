#!/usr/bin/env python3
"""Stage original neutral primitives + reviewed source only; never invoke VICE."""
from __future__ import annotations
import argparse, hashlib, json, os, pathlib, sys, uuid

REPO = pathlib.Path(__file__).resolve().parents[2]
PROJECT = uuid.UUID('a2cdfdf3-6cd6-5b14-ab10-0b71f185f61d')
PAD_BLOB = '7ec1ba94bba3e5719e950addb23da88416e58d47'
SOURCE_FILES = ('game/game.cpp','game/scene_bindings.hpp','game/palmetto/locomotion.hpp','game/palmetto/arcade_reactions.hpp',
    'game/palmetto/context_controls.hpp','game/palmetto/rig_profile.hpp','game/palmetto/contact_gait.hpp','game/palmetto/vice_bridge.hpp','game/palmetto/scene_roles.hpp','game/palmetto/interaction_window.hpp',
    'game/palmetto/native_input.hpp','game/palmetto/radio_port.hpp','game/palmetto/runtime_module.hpp',
    'game/palmetto/radio_display.hpp','game/palmetto/local_radio_provider.hpp','game/palmetto/local_radio_session.hpp',
    'game/palmetto/commerce_spec.hpp','game/palmetto/commerce_port.hpp','game/palmetto/wardrobe.hpp',
    'game/palmetto/context_use.hpp','game/palmetto/red_roo.hpp','game/palmetto/signature_emote.hpp','game/palmetto/vehicle_drivetrain_hud.hpp')

def uid(role): return str(uuid.uuid5(PROJECT, role))
def blob_hash(data): return hashlib.sha1(b'blob '+str(len(data)).encode()+b'\0'+data).hexdigest()
def read_source(path):
    if not path.is_file() or path.is_symlink(): raise ValueError('source unavailable or unsafe')
    data=path.read_bytes();data.decode('utf-8');return data

def box_source(mesh_id,name,color,bottom=False):
    # Original generated six-face prism. Unit dimensions, independent normals/UVs.
    faces=(((1,0,0),(0,0,-1),(0,1,0)),((-1,0,0),(0,0,1),(0,1,0)),((0,1,0),(1,0,0),(0,0,-1)),
           ((0,-1,0),(1,0,0),(0,0,1)),((0,0,1),(1,0,0),(0,1,0)),((0,0,-1),(-1,0,0),(0,1,0)))
    out=['vice-mesh-source 2',f'name {name}',f'id {mesh_id}']
    for normal,u,v in faces:
        for a,b,tx,ty in ((-.5,-.5,0,0),(.5,-.5,1,0),(.5,.5,1,1),(-.5,.5,0,1)):
            point=[normal[i]*.5+u[i]*a+v[i]*b for i in range(3)]
            if bottom:point[1]+=.5
            out.append('vertex '+' '.join(f'{x:g}' for x in (*point,*color,*normal,tx,ty)))
    for i in range(0,24,4):out.extend((f'triangle {i} {i+1} {i+2}',f'triangle {i} {i+2} {i+3}'))
    return '\n'.join(out)+'\n'

def fixture():
    roles={role:uid(role) for role in ('world-environment','player-spawn','player-character','camera','vehicle-carrier','npc-population-1','npc-population-2')}
    meshes={'ground':uid('neutral-ground-mesh'),'actor':uid('neutral-actor-mesh'),'car':uid('neutral-car-mesh'),'npc':uid('neutral-npc-mesh')}
    material=uid('chassis-material');light=uid('directional-light')
    files={}
    names={'ground':(0.31,0.36,0.39),'actor':(0.85,0.61,0.3),'car':(0.19,0.48,0.69),'npc':(0.57,0.76,0.36)}
    for k,mesh in meshes.items():files[f'assets/meshes/{k}.vmesh']=box_source(mesh,'neutral_'+k,names[k],k in ('actor','npc'))
    def entity(role,fields): return f'entity {roles[role]} {fields}'
    box_static='rigid_box static 0.5 0.5 0.5 0 0 0 0 0 0 1 0 discrete solid'
    box_dynamic='rigid_box dynamic 0.5 0.5 0.5 0 0 0 0 0 0 0 0.05 continuous solid'
    def cap(h,r,mass):return f'character {h} {r} {mass} 100 0.78 0.3 0.4 0 0 0 0 0 0 0'
    def visual(mesh):return f'resource render_mesh {meshes[mesh]}'
    world=['vice-world-source 1',*(f'resource {v}' for v in meshes.values()),f'material {material} "Neutral chassis" 360 0.1 0.05 none',
           'region 1 10 0 0 0 0 0 0 full none',
           entity('world-environment',f'spatial 0 -0.5 0 1 transform 0 0 0 1 32 1 32 {box_static} {visual("ground")}'),
           entity('player-spawn','spatial 0 0.1 0 1'),
           entity('player-character',f'spatial 0 0.1 0 1 transform 0 0 0 1 0.65 1.5 0.65 {cap(1.5,.31,60)} {visual("actor")}'),
           entity('camera','spatial 0 2.8 -4.1 1 transform 0 1 0 0 1 1 1 camera perspective 62 0.05 100 primary'),
           entity('vehicle-carrier',f'spatial -2.3 0.65 0.3 1 transform 0 0 0 1 1.6 0.5 3.2 {box_dynamic} material {material} vehicle 2.2 1.35 0 0.3 0.4 25000 3000 5000 10000 3500 0.48 0.95 0 0 0 0 {visual("car")}'),
           entity('npc-population-1',f'spatial 0 0.1 1.5 1 transform 0 0 0 1 0.6 1.4 0.6 {cap(1.4,.29,55)} {visual("npc")}'),
           entity('npc-population-2',f'spatial 2 0.1 3.4 1 transform 0 0 0 1 0.6 1.4 0.6 {cap(1.4,.29,55)} {visual("npc")}'),
           f'entity {light} spatial 0 12 0 1 light directional 0.95 0.9 0.82 0.7 enabled']
    files['assets/worlds/neutral.vworld']='\n'.join(world)+'\n'
    files['palmetto-neutral.viceproj']=f'vice-project 1\nid {PROJECT}\nname "Palmetto neutral mechanics fixture"\ngame_name "Palmetto neutral fixture"\ngame_target "palmetto-neutral"\nassets "assets"\nstartup_world "worlds/neutral.vworld"\n'
    files['neutral-role-receipt.json']=json.dumps({'schema_version':1,'project_uuid':str(PROJECT), 'roles':roles,
        'render_material_role':'neutral-scenery','material_mode':'original vertex colors only', 'radio_program':None,
        'neutral_fixture':True,'native_ready':False,'source_only':True,'assets':'original generated neutral primitives'},sort_keys=True,indent=2)+'\n'
    return files,roles

def stage(output, native_pad=None):
    output=pathlib.Path(output)
    if output.exists() or output.is_symlink() or not output.parent.is_dir():raise ValueError('new output directory in existing safe parent required')
    files,roles=fixture();source_names=list(SOURCE_FILES)
    # Optional separately reviewed source already present only. Do not vendor/fetch.
    if (REPO/'game/palmetto/radio.hpp').is_file():source_names.append('game/palmetto/radio.hpp')
    source={name:read_source(REPO/name) for name in source_names}
    # Catch drift between neutral scene role manifest and compiled source header.
    header=source['game/scene_bindings.hpp'].decode()
    if str(PROJECT) not in header or any(role not in header for role in roles.values()):raise ValueError('neutral role header mismatch')
    if native_pad is not None:
        path=pathlib.Path(native_pad)
        if not path.is_absolute() or path.is_symlink():raise ValueError('explicit absolute provider header required')
        data=read_source(path)
        if blob_hash(data)!=PAD_BLOB:raise ValueError('existing native provider blob mismatch')
        # Private generated file references external reviewed header; no copied provider bytes.
        escaped=json.dumps(os.fspath(path))
        source['game/palmetto_local_pad_provider.hpp']=(f'#pragma once\n#include {escaped}\ninline palmetto::PadSample sample_palmetto_native_pad() noexcept {{try {{return palmetto::map_existing_native_pad(crashout_radio_native::poll());}} catch (...) {{return {{}};}}}}\n').encode()
    output.mkdir(mode=0o700,exist_ok=False)
    for name,data in {**{k:v.encode('utf-8') for k,v in files.items()},**source}.items():
        destination=output/name;destination.parent.mkdir(parents=True,exist_ok=True)
        with destination.open('xb') as f:f.write(data)
    print('STAGED_NEUTRAL_SOURCE_ONLY; no engine, runtime, rig, radio, native build or media executed')

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=pathlib.Path,required=True)
    p.add_argument('--native-pad-header',type=pathlib.Path,help='optional exact authorized external provider; not copied')
    a=p.parse_args()
    try: stage(a.out,a.native_pad_header)
    except (ValueError,OSError,UnicodeError):print('BLOCKED_NEUTRAL_STAGE',file=sys.stderr);return 2
    return 0
if __name__=='__main__':raise SystemExit(main())
