"""Shared minimal beveled mesh source routines for optional Palmetto architectural authoring."""
from __future__ import annotations
import collections,hashlib,json,math,pathlib,uuid
import numpy as np
PI=math.pi
P=pathlib.Path
ROOT_UUID=uuid.uuid5(uuid.NAMESPACE_URL,"pajic-studios/project-palmetto/original-zoo-art-kit/v1")
def ident(k): return str(uuid.uuid5(ROOT_UUID,k))
def add(a,b):return tuple(x+y for x,y in zip(a,b))
def sub(a,b):return tuple(x-y for x,y in zip(a,b))
def mul(a,s):return tuple(x*s for x in a)
def dot(a,b):return sum(x*y for x,y in zip(a,b))
def cross(a,b):return(a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def length(a):return math.sqrt(dot(a,a))
def unit(a):
    n=length(a)
    if n<1e-10:raise ValueError("zero direction")
    return mul(a,1/n)
def average(points):return tuple(sum(x)/len(points) for x in zip(*points))
def fmt(x):return format(0.0 if abs(x)<1e-8 else x,'.8g')
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def put(p,b):
    p.parent.mkdir(parents=True,exist_ok=True)
    with p.open('xb') as f:f.write(b)
def text(p,s):put(p,s.encode('ascii'))
def jsonnew(p,v):put(p,(json.dumps(v,indent=2,sort_keys=True,allow_nan=False)+'\n').encode())
# PBR surfaces are original deterministic procedural maps: all materials opaque.
# UV scale is meters per repeat except authored leaf/sign/ripple UV coordinates.
M={
 'limestone':((151,135,108),.86,0,1.0,.92,'stone'),
 'limestone_cap':((191,176,148),.78,0,.82,.58,'stone'),
 'concrete':((180,170,149),.86,0,.70,.75,'concrete'),
 'cypress':((142,103,66),.65,0,.64,.55,'wood'),
 'steel':((49,62,57),.55,.67,.65,.20,'metal'),
 'fastener':((139,143,138),.37,.86,.38,.10,'metal'),
 'bark':((118,95,73),.91,0,.5,.92,'bark'),
 'palm_leaf':((73,116,42),.67,0,1,.50,'leaf'),
 'broad_leaf':((48,94,46),.63,0,1,.44,'leaf'),
 'new_leaf':((109,142,55),.68,0,1,.45,'leaf'),
 'soil':((105,81,52),.95,0,.80,.88,'soil'),
 'grit':((163,148,118),.92,0,.75,.72,'grit'),
 'water':((62,113,110),.24,0,1,.33,'water'),
 'litter':((121,83,39),.9,0,1,.5,'leaf'),
 'sign':((255,255,255),.74,0,1,.15,'sign'),
}
class Mesh:
 def __init__(self,name): self.name=name;self.data=collections.defaultdict(list);self.collision=[]
 def poly(self,mat,pts,out,uv=None,norms=None,shade=1.,scale=None):
    n=unit(cross(sub(pts[1],pts[0]),sub(pts[2],pts[0])))
    if dot(n,out)<0:
        pts=list(reversed(pts));n=mul(n,-1)
        if uv is not None:uv=list(reversed(uv))
        if norms is not None:norms=list(reversed(norms))
    if uv is None:
        axis=max(range(3),key=lambda a:abs(n[a])); u,v=[a for a in range(3) if a!=axis]; d=scale or M[mat][3]
        uv=[(p[u]/d,p[v]/d) for p in pts]
    if norms is None:norms=[n]*len(pts)
    col=(shade,shade,shade)
    rows=[(*p,*col,*unit(q),*t) for p,q,t in zip(pts,norms,uv)]
    for i in range(1,len(rows)-1):
        tri=(rows[0],rows[i],rows[i+1])
        if length(cross(sub(tri[1][:3],tri[0][:3]),sub(tri[2][:3],tri[0][:3])))<1e-9:raise ValueError("degenerate face "+self.name+" "+mat)
        self.data[mat].append(tri)
 def box(self,mat,c,s,b=.012,shade=1.,yaw=0.):
    h=mul(s,.5); b=min(b,min(h)*.45); k=tuple(x-b for x in h)
    def transform(p):return add(c,(p[0]*math.cos(yaw)+p[2]*math.sin(yaw),p[1],-p[0]*math.sin(yaw)+p[2]*math.cos(yaw)))
    def emit(points,out,axes):
        d=M[mat][3]
        a,d2=axes
        if mat=='cypress' and s[d2]>s[a]:a,d2=d2,a
        uv=[(q[a]/d,q[d2]/d) for q in points]
        norm=(out[0]*math.cos(yaw)+out[2]*math.sin(yaw),out[1],-out[0]*math.sin(yaw)+out[2]*math.cos(yaw))
        self.poly(mat,[transform(q) for q in points],norm,uv=uv,shade=shade)
    for a in range(3):
      u,v=[i for i in range(3) if i!=a]
      for sign in [-1,1]:
        pts=[]
        for x,y in [(-1,-1),(1,-1),(1,1),(-1,1)]:
          p=[0.,0.,0.];p[a]=sign*h[a];p[u]=x*k[u];p[v]=y*k[v];pts.append(tuple(p))
        n=[0.,0.,0.];n[a]=sign;emit(pts,n,(u,v))
    for a in range(3):
      for z in range(a+1,3):
        t=3-a-z
        for sa in [-1,1]:
          for sz in [-1,1]:
            pts=[]
            for aa,zz,tt in [(h[a],k[z],-1),(h[a],k[z],1),(k[a],h[z],1),(k[a],h[z],-1)]:
              p=[0.,0.,0.];p[a]=sa*aa;p[z]=sz*zz;p[t]=tt*k[t];pts.append(tuple(p))
            n=[0.,0.,0.];n[a]=sa;n[z]=sz;emit(pts,n,(t,a))
    for sx in [-1,1]:
      for sy in [-1,1]:
        for sz in [-1,1]:
          sig=(sx,sy,sz);pts=[]
          for a in range(3):pts.append(tuple(sig[j]*(h[j] if j==a else k[j]) for j in range(3)))
          emit(pts,sig,(0,2))
 def tube(self,mat,a,b,r1,r2=None,n=16,shade=1.,cap=True):
    d=unit(sub(b,a));u=unit(cross(d,(0,1,0) if abs(d[1])<.92 else (1,0,0)));v=cross(d,u)
    r2=r1 if r2 is None else r2;L=length(sub(b,a));scale=M[mat][3]
    rings=[];rad=[]
    for i in range(n+1):
      q=add(mul(u,math.cos(i*2*PI/n)),mul(v,math.sin(i*2*PI/n)));rad.append(q);rings.append((add(a,mul(q,r1)),add(b,mul(q,r2))))
    for i in range(n):
      j=i+1;q=average([rad[i],rad[j]])
      pts=[rings[i][0],rings[j][0],rings[j][1],rings[i][1]]
      # Tangential smooth normals, with slope correction for taper.
      nr=[unit(add(rad[k],mul(d,(r1-r2)/L))) for k in [i,j,j,i]]
      uv=[(i/n*2*PI*r1/scale,0),(j/n*2*PI*r1/scale,0),(j/n*2*PI*r1/scale,L/scale),(i/n*2*PI*r1/scale,L/scale)]
      self.poly(mat,pts,q,uv=uv,norms=nr,shade=shade)
    if cap:
      for j,center,normal in [(0,a,mul(d,-1)),(1,b,d)]:
       self.poly(mat,[rings[i][j] for i in range(n)],normal,shade=shade)
 def collbox(self,c,size):self.collision.append({'shape':'box','local_center_y_up_m':c,'size_m':size,'status':'collision_candidate_non_rendering'})
 def bounds(self):
    p=np.array([r[:3] for t in self.data.values() for tri in t for r in tri]);return [p.min(0).tolist(),p.max(0).tolist()]

def mesh_assets(out,asset,mats):
  records=[]
  for mat,triangles in sorted(asset.data.items()):
    # V2 source split at bounded triangles, stable per-material identity.
    for part,start in enumerate(range(0,len(triangles),18000)):
      ts=triangles[start:start+18000];verts=[];lookup={};idx=[];actual=[]
      for tri in ts:
        face=[]
        for r in tri:
          q=tuple(float(fmt(x)) for x in r)
          if q not in lookup:lookup[q]=len(verts);verts.append(q)
          face.append(lookup[q])
        idx.append(face)
      mid=ident(f'mesh/{asset.name}/{mat}/{part}');rel=f'zoo_art/meshes/{asset.name}/{mat}-{part:02d}.vmesh'
      lines=['vice-mesh-source 2','name '+asset.name+'_'+mat+'_'+str(part),'id '+mid,'virtual_geometry dense','collision none']+['vertex '+' '.join(map(fmt,(*q[:10],1-q[10]))) for q in verts]+['triangle '+' '.join(map(str,t)) for t in idx]
      text(out/'assets'/rel,'\n'.join(lines)+'\n')
      records.append({'mesh_id':mid,'material_id':mats[mat]['id'],'material':mat,'source':rel,'sha256':sha(out/'assets'/rel),'vertex_count':len(verts),'triangle_count':len(idx),'lod':'LOD0_closeup','render_only':True})
  return {'asset_key':asset.name,'asset_id':ident('asset/'+asset.name),'units':'metres','basis':'VICE Y-up, right-handed, X width / Z depth; origin local floor center','bounds_y_up_m':asset.bounds(),'meshes':records,'vertex_count':sum(r['vertex_count'] for r in records),'triangle_count':sum(r['triangle_count'] for r in records),'collision_candidates':asset.collision,'collision_active':False}
