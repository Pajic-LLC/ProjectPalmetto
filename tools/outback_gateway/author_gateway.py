#!/usr/bin/env python3
"""Measured themed trail shade gateway; original construction with exact existing PBR/sign atlas."""
import argparse,hashlib,json,math,uuid,sys
from pathlib import Path as P
import numpy as np
if not __debug__:raise RuntimeError("Do not disable authored scene guards")
NS=uuid.UUID("f5e4f4ee-cb58-4f9c-ac09-1b1ad0615022")
def uid(k):return str(uuid.uuid5(NS,k))
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def fmt(xs):return " ".join("%.9g"%float(x) for x in xs)
def author(a):
 import gateway_mesh as art
 m=json.loads(a.manifest.read_text());l=json.loads(a.layout.read_text())
 old=a.world.read_text().splitlines();ref=a.reference_world.read_text().splitlines() # Stage09 exact preimage identity
 assert sha(a.reference_world)==m["stage09_material_edges"]["new_world_sha256"]
 # The selected corridor is the previously authored "Outback Story Walk" segment.
 # Do not alter the current combined world. Existing before-world source rows must
 # all still exist verbatim, allowing only the independently guarded additive art.
 assert set(ref)<=set(old)
 assert not a.output.exists() and l["project_uuid"]==m["project_uuid"]
 nodes=l["nodes"];start=np.asarray(nodes["fictional_outback_story"],float);finish=np.asarray(nodes["south_fork"],float)
 direction=(finish-start)/np.linalg.norm(finish-start)
 center=start+6.25*direction
 across=np.array([-direction[1],direction[0]])
 # Local +Z points down the existing walk, local X is the right side.
 yaw=math.atan2(direction[0],direction[1]);co,si=math.cos(yaw),math.sin(yaw);half_span=3.4
 def worldpos(p):
  x,y,z=p
  return (center[0]+co*x+si*z,y,center[1]-si*x+co*z)
 supports=[np.asarray(worldpos((x,.002,0)))[[0,2]] for x in (-half_span,half_span)]
 # Exact route and scene preimages for posts (roof intentionally spans the existing trail).
 roads=[]
 for r in l["routes"]:
  for x,y in zip(r["nodes"],r["nodes"][1:]):roads.append((np.asarray(nodes[x]),np.asarray(nodes[y]),r["width_m"]*.5))
 def road(p):
  return min(np.linalg.norm(p-x-(y-x)*np.clip((p-x)@(y-x)/((y-x)@(y-x)),0,1))-w for x,y,w in roads)
 clearance=min(road(p)-.55 for p in supports);assert clearance>.8
 for q in m["stage07_spawn_authoring"]["beds"]:
  for p in supports:
   assert ((p[0]-q["center"][0])/(q["rx"]+.55))**2+((p[1]-q["center"][1])/(q["rz"]+.55))**2>1.02
 assets={q["asset_key"]:q for q in m["assets"]}
 nearby_tree=1000.;rootclear=1000.
 for placement in m["placements"]:
  k=placement["asset_key"];ar=assets[k];bounds=ar.get("bounds_y_up_m")
  if not bounds or k.startswith("surface") or "grade" in k or "route" in k or "stage09_path" in k:continue
  pos=np.asarray(placement["position_y_up_m"])[[0,2]];lo,hi=np.asarray(bounds)*np.asarray(placement["scale"])
  radius=max(np.linalg.norm([x,z]) for x in [lo[0],hi[0]] for z in [lo[2],hi[2]])
  if hi[1]>3.8:nearby_tree=min(nearby_tree,float(np.linalg.norm(center-pos)-radius))
  if not any(tag in k for tag in ("grass","leaves")):
   rootclear=min(rootclear,min(float(np.linalg.norm(s-pos)-max(.4,.55*radius)-.42) for s in supports))
 assert nearby_tree>3.95 and rootclear>.25
 rigid_clear=999.
 for line in old:
  t=line.split()
  if len(t)<7 or t[0]!="entity" or t[2]!="spatial":continue
  pos=np.asarray([float(t[3]),float(t[5])]);distance=min(float(np.linalg.norm(pos-p)) for p in supports)
  assert distance>.52,("existing entity center near planned support",t[1])
  if "rigid_box" in t and "transform" in t:
   j=t.index("rigid_box");half=np.asarray(t[j+2:j+5],float)*np.asarray(t[12:15],float)
   if half[0]>100:continue # original continuous terrain-grade collider
   rigid_clear=min(rigid_clear,distance-float(np.linalg.norm(half[[0,2]]))-.52)
 assert rigid_clear>.9
 mats=m["materials"]
 name="stage12_outback_trail_shade_gateway";q=art.Mesh(name)
 # Familiar existing timber, authentic layered foundations and metalwork:
 # a single shaded wayfinding landmark, no generic new low-poly props.
 for p in (-half_span,half_span):
  q.box("limestone",(p,.092,.0),(.72,.18,.72),b=.035,shade=.95)
  # Four courses with actual masonry seams and offset joints, no painted grout.
  for row in range(2):
   yy=.176+(.095 if row else 0)
   for j in range(3):
    xx=p-.24+j*.24
    for z in (-.267,.267):
     q.box("limestone",(xx,yy,z),(.231,.092,.184),b=.014,shade=.93+.035*((j+row)%3))
   for j in range(2):
    zz=-.126+j*.252
    for x in (p-.268,p+.268):
     q.box("limestone",(x,yy,zz),(.18,.092,.242),b=.014,shade=.96)
  q.box("limestone_cap",(p,.337,0),(.76,.075,.76),b=.025,shade=.98)
  q.box("steel",(p,.395,0),(.58,.047,.59),b=.008,shade=.92)
  q.box("steel",(p,.49,0),(.50,.15,.57),b=.008,shade=.89)
  # Solid engineered wooden post: subtle exposed laminate trim, no hollow card.
  q.box("cypress",(p,2.174,0),(.43,3.30,.49),b=.023,shade=.98)
  for sign in (-1,1):
   q.box("cypress",(p+sign*.173,2.18,sign*.247),(.042,3.23,.020),b=.005,shade=.93)
   q.box("cypress",(p+sign*.218,2.18,.16*sign),(.019,3.23,.04),b=.004,shade=.91)
  for z in (-.261,.261):
   for yy in (.46,.53,3.72):
    for x in (p-.13,p+.13):
     q.tube("fastener",(x,yy,z),(x,yy,z+math.copysign(.019,z)),.013,.011,n=16,shade=.86)
  # Steel saddle and short load-spreading cap, two separate metal faces.
  q.box("steel",(p,3.825,0),(.52,.25,.59),b=.011,shade=.85)
  for z in (-.36,.36):
   q.box("steel",(p,3.86,z),(.30,.13,.26),b=.012,shade=.87)
   for side in (-1,1):
    q.tube("fastener",(p+side*.151,3.865,z),(p+side*.17,3.865,z),.017,.015,n=18)
  # Under-canopy cantilever brackets create visible and plausible lateral support.
  for vz in (-1,1):
   for sx in (-1,1):
    x=p+sx*.19
    points=[(x,3.19,vz*.222),(x,3.82,vz*.222),(x,3.82,vz*.88)]
    q.poly("steel",points,(sx,0,0),shade=.89)
    q.poly("steel",[(x+sx*.013,y,z) for x,y,z in points],(-sx,0,0),shade=.86)
    q.tube("steel",(x,3.22,vz*.24),(x,3.81,vz*.88),.024,.024,n=12,shade=.89)
 # Two full-span engineered cypress members over the visitor corridor.
 for z in (-.49,.49):
  q.box("cypress",(0,3.995,z),(7.45,.335,.24),b=.022,shade=.97)
  q.box("steel",(0,3.812,z),(7.43,.025,.249),b=.005,shade=.92)
  for x in (-half_span,half_span):
    q.box("steel",(x,4.045,z),(.41,.32,.27),b=.009,shade=.88)
    for zsign in (-1,1):
     for dx in (-.115,.115):
      q.tube("fastener",(x+dx,4.085,z+zsign*.141),(x+dx,4.085,z+zsign*.157),.016,.014,n=18)
 # Individually chamfered narrow cypress shade slats with open light gaps,
 # authentic repeating geometry with non-uniform timber shade.
 for j in range(31):
  x=-3.60+j*.24
  q.box("cypress",(x,4.225,0),(.12,.145,2.06),b=.011,shade=.93+.045*math.sin(j*2.21)+.015*math.cos(j*.63))
  # End grain weather strip; real detail visible only when approaching.
  for z in (-1.02,1.02):
   q.box("cypress",(x,4.225,z),(.114,.116,.036),b=.005,shade=.87+.04*math.sin(j))
 for x in (-3.685,3.685):
  q.box("steel",(x,4.223,0),(.055,.145,2.14),b=.009,shade=.86)
 for z in (-1.03,1.03):
  q.box("cypress",(0,4.239,z),(7.45,.185,.08),b=.010,shade=.94)
 # Identical established Outback Trail atlas region; no invented logo or placeholder.
 rec=next(r for r in assets["entry_sign_outback_welcome"]["meshes"] if r["material"]=="wayfinding_atlas")
 atlas=a.private_assets/rec["source"];assert sha(atlas)==rec["sha256"]
 vals=[tuple(map(float,line.split()[-2:])) for line in atlas.read_text().splitlines() if line.startswith("vertex ")]
 u0=min(v[0]for v in vals);u1=max(v[0]for v in vals);v0=1-max(v[1]for v in vals);v1=1-min(v[1]for v in vals)
 assert .002<u0<.003 and .497<u1<.499 and .003<v0<.004 and .165<v1<.166
 # Two-sided sign header suspended clear above people, aligned to route.
 sy=3.766;sign_w=3.21;sign_h=.994;z0=-.741
 q.box("steel",(0,sy,z0),(sign_w+.09,sign_h+.065,.105),b=.018,shade=.84)
 for zsign in (-1,1):
  z=z0+zsign*.055
  if zsign<0:points=[(sign_w/2,sy-sign_h/2,z),(-sign_w/2,sy-sign_h/2,z),(-sign_w/2,sy+sign_h/2,z),(sign_w/2,sy+sign_h/2,z)]
  else:points=[(-sign_w/2,sy-sign_h/2,z),(sign_w/2,sy-sign_h/2,z),(sign_w/2,sy+sign_h/2,z),(-sign_w/2,sy+sign_h/2,z)]
  q.poly("wayfinding_atlas",points,(0,0,zsign),uv=[(u0,v0),(u1,v0),(u1,v1),(u0,v1)])
 for x in (-1.25,1.25):
  q.tube("steel",(x,4.22,z0),(x,4.29,z0+.05),.018,.018,n=16,shade=.93)
 # Exact coarse supports and overhead members, no invisible barrier across trail.
 collision=[]
 for x in (-half_span,half_span):collision.append(((x,1.916,0),(.76,3.83,.76),"post"))
 for z in (-.49,.49):collision.append(((0,3.995,z),(7.45,.335,.24),"beam"))
 collision.append(((0,sy,z0),(sign_w+.09,sign_h+.065,.105),"sign"))
 assert min(p[1]-s[1]/2. for p,s,k in collision if k!="post")>3.2
 for p,s,k in collision:
  if k=="post":assert road(np.asarray(worldpos(p))[[0,2]])-math.hypot(s[0],s[2])/2.>.8
 a.output.mkdir(parents=True,exist_ok=False);asset=art.mesh_assets(a.output,q,mats)
 assert asset["triangle_count"]<12500 and len(asset["meshes"])<=6
 existing_resources={s.split()[1] for s in old if s.startswith("resource ")};add=[];new=[]
 for i,rec in enumerate(asset["meshes"]):
  mid,mat=rec["mesh_id"],rec["material_id"];assert mid not in existing_resources and mat in existing_resources
  add.append("resource "+mid);new.append(f"entity {uid(name+'/part/'+str(i))} spatial {fmt((center[0],.002,center[1]))} 1 transform 0 {math.sin(yaw*.5):.9g} 0 {math.cos(yaw*.5):.9g} 1 1 1 resource render_mesh {mid} resource render_material {mat}")
 for i,(p,s,k) in enumerate(collision):
  pos=worldpos(p);pos=(pos[0],pos[1]+.002,pos[2]);new.append(f"entity {uid(name+'/collision/'+str(i))} spatial {fmt(pos)} 1 transform 0 {math.sin(yaw*.5):.9g} 0 {math.cos(yaw*.5):.9g} {fmt(s)} rigid_box static 0.5 0.5 0.5 0 0 0 0 0 0 .86 0 discrete solid")
 assert not {q.split()[1] for q in new}&{q.split()[1] for q in old if q.startswith("entity ")}
 r=next(i for i,v in enumerate(old) if v.startswith("region "))
 after=a.output/"outback_shade_gateway.vworld";after.write_text("\n".join(old[:r]+add+old[r:]+new)+"\n")
 manifest={"asset":asset,"placement":{"asset_key":asset["asset_key"],"key":"stage12/outback-shade-gateway","position_y_up_m":[float(center[0]),.002,float(center[1])],"scale":[1,1,1],"yaw_radians":yaw},"new_resources":[x.split()[1] for x in add],"new_entities":new,"before_world_sha256":sha(a.world),"after_world_sha256":sha(after),"source_review_only":True,"min_post_route_edge_clearance_m":clearance,"min_post_existing_rigid_clearance_m":rigid_clear,"min_post_existing_root_clearance_m":rootclear,"min_gateway_center_to_existing_tree_crown_boundary_m":nearby_tree,"clear_height_m":min(p[1]-s[1]/2. for p,s,k in collision if k!="post"),"exact_sign_uv_preimage_sha256":sha(atlas),"new_texture_bytes":0,"new_materials":0,"existing_rows_changed":0}
 (a.output/"stage12-receipt.json").write_text(json.dumps(manifest,indent=2)+"\n")
 print("COHERENT VISITOR SHADE",asset["triangle_count"],"tris",len(asset["meshes"]),"material groups; route clearance",clearance,"solid clearance",rigid_clear,"head height",manifest["clear_height_m"],"tree crown boundary",nearby_tree,flush=True)
if __name__=="__main__":
 p=argparse.ArgumentParser()
 for k in ("manifest","layout","reference_world","world","private_assets","output"):p.add_argument(k,type=P)
 author(p.parse_args())
