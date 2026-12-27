#!/usr/bin/env python3
"""Private offline animal-coat detail authoring. Operates on actual tagged rest-pose UV/skin data."""
import argparse,hashlib,json,math,shlex
from pathlib import Path
import numpy as np

def sha(f):return hashlib.sha256(f.read_bytes()).hexdigest()
def norm(a):return a/np.maximum(np.linalg.norm(a,axis=-1,keepdims=True),1e-12)
def load_ppm(path):
 data=path.read_bytes();h,w,scale,*_=data.split(b"\n",3)
 if h!=b"P6" or scale!=b"255":raise ValueError("Expected exact binary RGB PPM")
 a,b=map(int,w.split());return np.frombuffer(data.split(b"\n",3)[3],np.uint8).reshape(b,a,3).copy()
def mip(a):return np.uint8(np.floor(a.reshape(a.shape[0]//2,2,a.shape[1]//2,2,3).mean(axis=(1,3))+.5))
def angles(n):
 d=n/127.5-1
 return np.degrees(np.arctan2(np.linalg.norm(d[...,:2],axis=-1),d[...,2]))
def field(group):
 # Direction is deliberately tied to measured coat anatomy (hipwards on torso,
 # towards the tail tip). Low-frequency clumps have 20–38 mm lateral correlation;
 # finer irregular fibers add modest relief without generating repetitive stripes.
 growth=norm(np.asarray([0,-.68,-.73] if group==1 else [0,-.48,-.88]))
 cross=norm(np.cross(growth,[1.,0,0.]));side=norm(np.cross(cross,growth))
 rng=np.random.default_rng(12063+group);waves=[]
 for i in range(14):
  a=rng.uniform(0,2*math.pi)
  transverse=np.cos(a)*side+np.sin(a)*cross
  freq=rng.uniform(27,48) if i<9 else rng.uniform(88,154)
  l=rng.uniform(3.5,8.5) if i<9 else rng.uniform(6.0,16.0)
  k=(transverse*freq+growth*l)*2*np.pi
  amp=(.00029 if i<9 else .000052)*rng.uniform(.72,1.22)
  waves.append((k,amp,rng.uniform(0,2*math.pi)))
 return waves

def source_file(src, config, name):
 entry=config[name]
 rel=Path(entry["path"])
 if rel.is_absolute() or ".." in rel.parts:
  raise ValueError("Source file must be inside the explicitly chosen private kit")
 file=(src/rel).resolve()
 if not file.is_relative_to(src.resolve()) or not file.is_file() or sha(file)!=entry["sha256"]:
  raise ValueError("Wrong source preimage for "+name)
 return file

def author(src,out,config):
 if out.exists():raise FileExistsError("Fresh candidate only")
 norm_file=source_file(src,config,"normal")
 geo=source_file(src,config,"mesh")
 rig=source_file(src,config,"rig")
 desc=source_file(src,config,"normal_descriptor")
 if norm_file.with_suffix(".vtex")!=desc:
  raise ValueError("Preserve original descriptor next to its exact normal source")
 descriptor=desc.read_text().splitlines()
 if "color_space linear" not in descriptor or "id "+norm_file.stem not in descriptor:
  raise ValueError("Refuse non-linear or misbound normal descriptor")
 expected={geo:config["mesh"]["sha256"],rig:config["rig"]["sha256"],norm_file:config["normal"]["sha256"]}
 a=load_ppm(norm_file);height,width,_=a.shape
 if (height,width)!=(2048,2048):raise ValueError("Coat atlas expected 2048 square")
 vertices=[];n=[];uv=[];tris=[]
 with geo.open() as f:
  for l in f:
   t=l.split()
   if t[0]=="vertex":vertices.append([float(s) for s in t[1:4]]);n.append([float(s) for s in t[7:10]]);uv.append([float(s) for s in t[10:12]])
   elif t[0]=="triangle":tris.append([int(s) for s in t[1:4]])
 v=np.asarray(vertices);n=np.asarray(n);uv=np.asarray(uv);tris=np.asarray(tris)
 if (len(v),len(tris))!=tuple(config["geometry_counts"]) or uv.min()<0 or uv.max()>1:raise ValueError("Unexpected coat UV topology")
 nodes=[]
 with rig.open() as f:
  for l in f:
   if l.startswith("node "):nodes.append(shlex.split(l)[1])
   if l.startswith("skin "):s=l.split();break
 nj,nv=int(s[2]),int(s[3]);joints=[nodes[int(s[4+17*i])] for i in range(nj)];iv=np.asarray(s[4+17*nj:],float).reshape(nv,8,2)
 if len(v)!=nv:raise ValueError("Skin weights must match actual vertices")
 groups=[{"hips","spine_1","spine_2","spine_3"},{j for j in joints if j.startswith("tail_")}]
 role=np.zeros(len(tris),np.int8)
 for kind,g in enumerate(groups,1):
  ws=np.where(np.isin(iv[:,:,0],[joints.index(j) for j in g]),iv[:,:,1],0).sum(axis=1)
  role[np.all(ws[tris]>.74,axis=1)]=kind
 # Rasterize every triangle, including eyes/paws/head/other excluded areas.
 # Shared/overlapping UV pixels are not changed; raster boundaries fade.
 owners=np.full((height,width),-1,np.int32)
 def raster(i):
  q=uv[tris[i]]*[width,height]-.5
  l0=np.maximum(np.ceil(q.min(axis=0)).astype(int),0);h0=np.minimum(np.floor(q.max(axis=0)).astype(int),[width-1,height-1])
  if np.any(h0<l0):return None
  a0,b0=q[1]-q[0],q[2]-q[0];det=a0[0]*b0[1]-a0[1]*b0[0]
  if abs(det)<1e-8:return None
  yy,xx=np.mgrid[l0[1]:h0[1]+1,l0[0]:h0[0]+1]
  dx,dy=xx-q[0,0],yy-q[0,1]
  u=(dx*b0[1]-dy*b0[0])/det;v0=(dy*a0[0]-dx*a0[1])/det
  inside=(u>=0)&(v0>=0)&(u+v0<=1)
  return yy[inside],xx[inside],u[inside],v0[inside]
 for i in range(len(tris)):
  r=raster(i)
  if r is None:continue
  y,x,_,_=r;owners[y,x]=np.where(owners[y,x]==-1,i,-2)
 unique=owners>=0;groupmap=np.zeros_like(owners,dtype=np.int8);groupmap[unique]=role[owners[unique]]
 # Six-texel inward feather never crosses an unapproved UV or mirrored overlap.
 fade=np.zeros_like(groupmap,dtype=np.float32);inside=groupmap>0
 for i in range(7):
  if i==0:remain=inside.copy()
  fade[remain]+=1/7
  q=remain.copy()
  q[1:,:]&=remain[:-1,:];q[:-1,:]&=remain[1:,:];q[:,1:]&=remain[:,:-1];q[:,:-1]&=remain[:,1:]
  q[0]=False;q[-1]=False;q[:,0]=False;q[:,-1]=False;remain=q
 output=a.copy();count=0;max_tilt=0.;edited_by_group={}
 old_norm=a.astype(np.float32)/127.5-1
 for kind in (1,2):
  waves=field(kind);gcount=0
  for i in np.flatnonzero(role==kind):
   r=raster(i)
   if r is None:continue
   y,x,s1,s2=r;valid=(owners[y,x]==i)&(old_norm[y,x,2]>.48)&(fade[y,x]>0)
   y,x,s1,s2=y[valid],x[valid],s1[valid],s2[valid]
   if not len(x):continue
   index=tris[i];p=v[index];u=uv[index];e1,e2=p[1]-p[0],p[2]-p[0];du1,du2=u[1]-u[0],u[2]-u[0];den=du1[0]*du2[1]-du1[1]*du2[0]
   if abs(den)<1e-10:continue
   tangent0=(e1*du2[1]-e2*du1[1])/den;bitangent0=(e2*du1[0]-e1*du2[0])/den
   bary=np.stack([1-s1-s2,s1,s2],axis=1);positions=bary@p
   normal=norm(bary@n[index]);tangent=norm(tangent0-normal*np.sum(normal*tangent0,axis=1,keepdims=True))
   bitangent=np.cross(normal,tangent);bitangent*=np.where((bitangent@bitangent0)<0,-1.,1.)[:,None]
   grad=np.zeros_like(positions)
   for k,amp,phase in waves:grad+=amp*np.cos(positions@k+phase)[:,None]*k[None,:]
   perturb=-np.stack((np.sum(grad*tangent,axis=1),np.sum(grad*bitangent,axis=1)),axis=1)
   mag=np.linalg.norm(perturb,axis=1,keepdims=True)
   perturb*=np.minimum(1.,.21/np.maximum(mag,1e-9))*fade[y,x,None]
   max_tilt=max(max_tilt,float(np.degrees(np.arctan(np.linalg.norm(perturb,axis=1))).max()))
   base=old_norm[y,x];slopes=base[:,:2]/base[:,2,None]+perturb
   target=norm(np.concatenate((slopes,np.ones((len(slopes),1))),axis=1))
   output[y,x]=np.uint8(np.clip(np.rint((target+1)*127.5),0,255))
   gcount+=len(x)
  edited_by_group[str(kind)]=gcount;count+=gcount
 changed=np.any(a!=output,axis=2)
 if np.any(changed&~inside) or count<10000 or max_tilt>12.0:raise RuntimeError("Coat edit mask or slope budget violated")
 # Match actual source UV samples and calculate normal-map filtering survival.
 # Keep only coarser pixels entirely within one uncontested target region.
 stats=[];before=a;after=output;valid=(groupmap==1).copy()
 for level in range(6):
  if valid.sum()>=8:
   x=angles(before)[valid];y=angles(after)[valid]
   stats.append({"extent":len(before),"valid_torso_pixels":int(valid.sum()),"normal_tilt_p50_before_after_degrees":[float(np.median(x)),float(np.median(y))],"normal_tilt_p95_before_after_degrees":[float(np.percentile(x,95)),float(np.percentile(y,95))]})
  if level<5:
   before=mip(before);after=mip(after)
   valid=valid.reshape(valid.shape[0]//2,2,valid.shape[1]//2,2).all(axis=(1,3))
 out.mkdir(parents=True,exist_ok=False);tex=out/"textures";tex.mkdir();dst=tex/norm_file.name
 dst.write_bytes(b"P6\n2048 2048\n255\n"+output.tobytes())
 (tex/desc.name).write_bytes(desc.read_bytes())
 # Keep identity and descriptor byte-identical, but content fingerprint must change
 # in the isolated trial after normal asset recook. All other source files untouched.
 receipt={"source_status":"candidate only, no native visual acceptance or installed changes","mesh_sha256":expected[geo],"rig_sha256":expected[rig],"normal_preimage_sha256":expected[norm_file],"normal_candidate_sha256":sha(dst),"normal_descriptor_sha256":sha(desc),"max_added_normal_tilt_degrees":max_tilt,"albedo_ORM_emissive_material_or_geometry_changes":0,"additional_texture_bytes":0,"outside_mask_changed_pixels":int(np.sum(changed&~inside)),"changed_pixels":int(changed.sum()),"eligible_raster_pixels":int(inside.sum()),"overlapping_uv_pixels_excluded":int((owners==-2).sum()),"edited_area_by_joint_group":edited_by_group,"mip_filter_survival":stats}
 (out/"fur-receipt.json").write_text(json.dumps(receipt,indent=2)+"\n")
 print(json.dumps(receipt,indent=2))
if __name__=="__main__":
 p=argparse.ArgumentParser()
 p.add_argument("source",type=Path);p.add_argument("manifest",type=Path);p.add_argument("fresh_output",type=Path);a=p.parse_args();author(a.source,a.fresh_output,json.loads(a.manifest.read_text()))
