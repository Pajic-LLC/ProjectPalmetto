#!/usr/bin/env python3
import argparse,math,json,hashlib,uuid
from pathlib import Path
import numpy as np
if not __debug__:raise RuntimeError("Do not disable authoring guards")
NS=uuid.UUID("9e103a16-df6b-40d7-8fd1-b4f1adf228d2")
def ident(s):return str(uuid.uuid5(NS,s))
def fmt(a):return " ".join("%.9g"%float(x) for x in a)
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
# From screen rays through the *actual* native tan gap (x292..461 y342..352),
# reserve inside the free land between two existing guest routes.
BED_RECIPES=[
 {"name":"entry_wetland_island","center":[10.7,-88.8],"radii":[3.,3.2],"height":.42,"plants":[
    ("tropical_broadleaf_understory",10.6,-90.35,1.43,1.50,.7),
    ("saw_palmetto_cluster",10.45,-87.4,1.42,1.47,1.3),
    ("tropical_broadleaf_understory",12.25,-88.6,1.38,1.47,-1.8)]},
 {"name":"arrival_hammock_island","center":[33.2,-89.4],"radii":[7.2,3.0],"height":.55,"plants":[
    ("saw_palmetto_cluster",28.6,-91.15,1.32,1.48,-1.2),
    ("tropical_broadleaf_understory",29.9,-89.05,1.58,1.70,1.1),
    ("tropical_broadleaf_understory",33.25,-88.8,1.47,1.61,2.8),
    ("tropical_broadleaf_understory",37.45,-89.05,1.55,1.65,-2.3)]}
]
def height(b,x,z):
 x0,z0=b["center"];rx,rz=b["radii"]
 xx=(x-x0)/rx;zz=(z-z0)/rz;r2=xx*xx+zz*zz
 if r2>=1:return 0
 return b["height"]*(1-r2)**1.65*(1+.15*math.sin(7*xx+2.5*zz)+.09*math.sin(8*zz-3*xx))+.002
def uv(p):
 return (p[0]/2.1,-p[2]/2.1)
def gen(b):
 # Smooth true ground dome with zero-area-free rings and closed silhouette at actual grade.
 n=104;nr=24;cx,cz=b["center"];rx,rz=b["radii"];verts=[(cx,height(b,cx,cz),cz)];faces=[]
 for k in range(1,nr+1):
  r=k/nr
  for j in range(n):
   a=j*2*math.pi/n; x=cx+rx*r*math.cos(a);z=cz+rz*r*math.sin(a);verts.append((x,max(.002,height(b,x,z)),z))
 for j in range(n):faces.append((0,1+(j+1)%n,1+j))
 for k in range(nr-1):
  for j in range(n):
   x0=1+k*n+j;x1=1+k*n+(j+1)%n;y0=x0+n;y1=x1+n
   faces.extend([(x0,y1,y0),(x0,x1,y1)])
 v=np.asarray(verts);idx=np.asarray(faces);nrm=np.zeros_like(v);norm=np.cross(v[idx[:,1]]-v[idx[:,0]],v[idx[:,2]]-v[idx[:,0]])
 if np.min(norm[:,1])<=1e-9:raise ValueError("invalid terrain winding")
 for i in range(3):np.add.at(nrm,idx[:,i],norm)
 nrm/=np.linalg.norm(nrm,axis=1,keepdims=True)
 mid=ident("mesh/"+b["name"]);rows=["vice-mesh-source 2","name "+b["name"],"id "+mid,"virtual_geometry dense","collision none"]
 for p,no in zip(v,nrm):
  # Preserve natural scanned forest-floor color (moist subtropical earth).
  rows.append("vertex "+fmt((*p,1.,1.,1.,*no,*uv(p))))
 rows.extend("triangle "+" ".join(map(str,q)) for q in faces)
 return mid,"\n".join(rows)+"\n",v,idx
def author(a):
 m=json.loads(a.manifest.read_text());l=json.loads(a.layout.read_text());rows=a.world.read_text().splitlines()
 assert sha(a.world)==m["stage09_material_edges"]["new_world_sha256"] and l["project_uuid"]==m["project_uuid"] and not a.output.exists()
 # Route clearance uses the actual source layout and full bed boundaries.
 roads=[]
 for r in l["routes"]:
  for u,v in zip(r["nodes"],r["nodes"][1:]):roads.append((np.asarray(l["nodes"][u]),np.asarray(l["nodes"][v]),r["width_m"]*.5))
 def road(p):
  return min(np.linalg.norm(p-x-(y-x)*np.clip(np.dot(p-x,y-x)/np.dot(y-x,y-x),0,1))-w for x,y,w in roads)
 assets={p["asset_key"]:p for p in m["assets"]};existing={};resi=set(r.split()[1] for r in rows if r.startswith("resource "))
 for q in rows:
  t=q.split()
  if "render_mesh" in t and "render_material" in t:existing.setdefault(t[t.index("render_mesh")+1],set()).add(t[t.index("render_material")+1])
 additions=[];resources=[];shapes=[];inst=[];cost=0;min_route=1000.;min_plant_route=1000.;provenance=[]
 seen=set()
 material=m["materials"]["stage06_scan_forest_floor"]["id"]
 assert material in resi
 for b in BED_RECIPES:
  cx,cz=b["center"];rx,rz=b["radii"]
  def is_inside(x,z):return ((x-cx)/rx)**2+((z-cz)/rz)**2<=1
  # No existing authored entity, collider, actor or marker is allowed within these two empty footprints.
  for line in rows:
   t=line.split()
   if len(t)>6 and t[0]=="entity" and t[2]=="spatial" and is_inside(float(t[3]),float(t[5])):
    raise RuntimeError("Occupied candidate island: "+t[1])
  mid,contents,points,idx=gen(b)
  clearance=min(road(p[[0,2]]) for p in points)
  if clearance<3.0:raise RuntimeError("Terrain intersects reserved route")
  min_route=min(min_route,float(clearance))
  cost+=len(idx);resources.append(mid);shapes.append((b["name"]+".vmesh",contents))
  additions.append(f"entity {ident(b['name']+'/render')} spatial 0 0 0 1 transform 0 0 0 1 1 1 1 resource render_mesh {mid} resource render_material {material}")
  additions.append(f"entity {ident(b['name']+'/collision')} spatial 0 0 0 1 transform 0 0 0 1 1 1 1 resource static_collision_mesh {mid}")
  for j,(k,x,z,s,sy,yaw) in enumerate(b["plants"]):
   assert is_inside(x,z)
   ar=assets[k];r=max(abs(np.asarray(ar["bounds_y_up_m"])[:,[0,2]]).ravel())*s
   # Ensure even broad foliage remains at least 0.8 m outside actual route edges.
   c=road(np.array([x,z]))-r;assert c>.8
   min_plant_route=min(min_plant_route,float(c))
   y=height(b,x,z);assert y>=.002
   pos=[x,y,z];scale=[s,sy,s];qid=2
   inst.append({"asset_key":k,"position_y_up_m":pos,"scale":scale,"yaw_radians":yaw,"key":b["name"]+"/"+str(j)})
   qy,qw=math.sin(yaw/2),math.cos(yaw/2)
   for part,rec in enumerate(ar["meshes"]):
    mesh,mat=rec["mesh_id"],rec["material_id"]
    assert existing.get(mesh)=={mat} and mesh in resi and mat in resi
    seen.update((mesh,mat))
    additions.append(f"entity {ident(b['name']+'/plant/'+str(j)+'/'+str(part))} spatial {fmt(pos)} 1 transform 0 {qy:.9g} 0 {qw:.9g} {fmt(scale)} resource render_mesh {mesh} resource render_material {mat}")
   cost+=ar["triangle_count"]
  provenance.append({"bed":b["name"],"new_mesh":mid,"mesh_triangles":len(idx),"route_clearance":clearance})
 assert cost<92000 and len(additions)<30
 existing_entities={p.split()[1] for p in rows if p.startswith("entity ")}
 assert all(q.split()[1] not in existing_entities for q in additions) and all(q not in resi for q in resources)
 a.output.mkdir(parents=True,exist_ok=False)
 for filename,text in shapes:(a.output/filename).write_text(text)
 i=next(i for i,l in enumerate(rows) if l.startswith("region "));world=a.output/"near_gap_islands.vworld"
 world.write_text("\n".join(rows[:i]+["resource "+q for q in resources]+rows[i:]+additions)+"\n")
 r={"status":"candidate; native sightline and frame cost not tested","new_entities":additions,"new_resources":resources,"existing_resource_preimages":sorted(seen),"before_sha":sha(a.world),"after_sha":sha(world),"source_meshes":{f:sha(a.output/f) for f,_ in shapes},"placements":inst,"beds":provenance,"min_route_edge_clearance_m":min_route,"min_foliage_route_edge_clearance_m":min_plant_route,"new_triangle_instances":cost,"new_materials":0,"new_texture_bytes":0,"existing_rows_changed":0}
 (a.output/"near-gap-receipt.json").write_text(json.dumps(r,indent=2)+"\n")
 print("PASS",len(resources),"actual berms",len(additions),"additive source rows",cost,"raw tris",min_route,"bed route clearance",min_plant_route,"foliage nominal route clearance")
if __name__=="__main__":
 p=argparse.ArgumentParser();[p.add_argument(k,type=Path) for k in ("manifest","layout","world","output")];author(p.parse_args())
