#!/usr/bin/env python3
"""Author dry trail-bed ground cover against measured existing terrain. No external assets."""
import argparse, collections, hashlib, json, math, random, uuid
from pathlib import Path
import numpy as np

# Preflight and topology assertions are part of the private-kit input contract.
# Do not permit optimized interpreter mode to remove them.
if not __debug__:
    raise RuntimeError("Run this authoring tool without python -O")

EXPECTED_BEDS = {"entry_north", "entry_south", "trail_turn", "canopy_mid"}

NS=uuid.UUID('834486cb-e005-4283-b78d-f1a951cdbb59')
def uid(k): return str(uuid.uuid5(NS,k))
def sha(p): return hashlib.sha256(p.read_bytes()).hexdigest()
def norm(a):
    a=np.asarray(a,dtype=float)
    n=np.linalg.norm(a)
    if n<1.e-10: raise ValueError("degenerate geometry")
    return a/n

class Bed:
    def __init__(self,b,root,world):
        self.b=b; self.x,self.z=b['center'];self.rx=b['rx'];self.rz=b['rz']
        hits=list(root.glob('stage07_outback_planting_'+b['name']+'/*.vmesh'))
        assert len(hits)==1 and sha(hits[0])==b['actual_mesh_source_sha256']
        rows=[x.split() for x in world if 'resource render_mesh '+b['actual_render_mesh']+' ' in x]
        assert len(rows)==1 and list(map(float,rows[0][3:6]))==[self.x,0.,self.z]
        assert list(map(float,rows[0][8:15]))==[0.,0.,0.,1.,1.,1.,1.]
        verts=[];faces=[]
        for row in hits[0].read_text().splitlines():
            t=row.split()
            if t and t[0]=='vertex':verts.append([float(k) for k in t[1:4]])
            if t and t[0]=='triangle':faces.append([int(k) for k in t[1:4]])
        v=np.array(verts)[np.array(faces)]; self.grid=collections.defaultdict(list);self.t=[]
        for tri in v:
            a,c,e=tri;dx=c[[0,2]]-a[[0,2]];dz=e[[0,2]]-a[[0,2]]
            det=dx[0]*dz[1]-dz[0]*dx[1]
            if abs(det)<1e-10:continue
            i=len(self.t);self.t.append((a[[0,2]],dx,dz,1./det,a[1],c[1]-a[1],e[1]-a[1]))
            for ix in range(math.floor(min(tri[:,0])*4),math.floor(max(tri[:,0])*4)+1):
                for iz in range(math.floor(min(tri[:,2])*4),math.floor(max(tri[:,2])*4)+1):self.grid[ix,iz].append(i)
    def height(self,x,z):
        px=x-self.x;pz=z-self.z
        hits=[]
        for i in self.grid[math.floor(px*4),math.floor(pz*4)]:
            a,u,v,inv,ay,dyu,dyv=self.t[i]; xx=px-a[0];zz=pz-a[1]
            s=(xx*v[1]-zz*v[0])*inv;t=(u[0]*zz-u[1]*xx)*inv
            if s>=-1e-7 and t>=-1e-7 and s+t<=1+1e-7:hits.append(ay+s*dyu+t*dyv)
        if not hits: raise ValueError('no actual terrain surface under dressing')
        return max(hits)

class Mesh:
    def __init__(self,name):
        self.name=name;self.v=[];self.faces=[]
    def vertex(self,p,uv,shade):
        i=len(self.v);self.v.append((np.array(p),uv,shade));return i
    def face(self,i,j,k,up=False):
        a,b,c=[self.v[p][0] for p in (i,j,k)]
        n=np.cross(b-a,c-a)
        assert np.linalg.norm(n)>1.e-10
        self.faces.append((i,k,j) if up and n[1]<0 else (i,j,k))
    def write(self,p):
        n=[np.zeros(3) for v in self.v]
        for tri in self.faces:
            a,b,c=[self.v[p][0] for p in tri];f=np.cross(b-a,c-a)
            for i in tri:n[i]+=f
        rows=['vice-mesh-source 2','name '+self.name,'id '+uid('mesh/'+self.name),'virtual_geometry dense','collision none']
        for (xyz,uv,shade),nn in zip(self.v,n):
            rows.append('vertex '+' '.join('%.9g'%v for v in (*xyz,*shade,*norm(nn),*uv)))
        rows.extend('triangle %d %d %d'%tri for tri in self.faces)
        p.write_text('\n'.join(rows)+'\n')

def main():
    ap=argparse.ArgumentParser();ap.add_argument('stage09_manifest',type=Path);ap.add_argument('stage09_world',type=Path);ap.add_argument('stage07_meshes',type=Path);ap.add_argument('new_output_dir',type=Path);a=ap.parse_args()
    m=json.loads(a.stage09_manifest.read_text()); world=a.stage09_world.read_text().splitlines()
    assert world[0]=='vice-world-source 1'
    stage=m['stage09_material_edges']
    assert sha(a.stage09_world)==stage['new_world_sha256']
    bed_inputs = m['stage07_spawn_authoring']['beds']
    if len(bed_inputs) != 4 or {b['name'] for b in bed_inputs} != EXPECTED_BEDS:
        raise ValueError("Required four distinct authored trail beds were not found")
    beds=[Bed(b,a.stage07_meshes,world) for b in bed_inputs]
    out=a.new_output_dir
    if out.exists():
        raise FileExistsError("Choose a fresh authoring directory")
    assets=out/'assets/zoo_art/meshes/stage10_trail_floor'
    mats={'leaves':'dry_fallen_leaf','twigs':'stage06_scan_bark','chips':'limestone'}
    meshes={k:Mesh('stage10_trail_floor_'+k) for k in mats}
    rr=random.Random(571003); counts={}; contacts=[]
    for bed in beds:
        # Three loose deposition pockets per bed. Bare ridgelines remain visible.
        c=collections.Counter()
        for j,(cx,cz,ang) in enumerate([(-.42,-.28,.7),(.31,-.19,2.0),(.05,.47,4.8)]):
            phase=rr.uniform(-.45,.45); ax=math.cos(ang+phase);az=math.sin(ang+phase)
            cx=bed.x+bed.rx*(cx+rr.uniform(-.07,.07));cz=bed.z+bed.rz*(cz+rr.uniform(-.06,.06))
            def pos(spread=1.):
                r=math.sqrt(rr.random());w=rr.uniform(0,2*math.pi)
                return cx+.64*spread*r*math.cos(w),cz+.33*spread*r*math.sin(w)
            def surface(x,z):return bed.height(x,z)
            # Curled, asymmetrically folded tapered blades. No alpha cutout or shadow decal.
            for leaf in range(rr.randint(11,17)):
                x,z=pos();angle=math.atan2(az,ax)+rr.gauss(0,.82);u=np.array([math.cos(angle),math.sin(angle)]);v=np.array([-u[1],u[0]])
                length=rr.uniform(.092,.235);half=length*rr.uniform(.12,.23);bend=rr.uniform(-.13,.13);fold=rr.uniform(.17,.45)
                warm=rr.uniform(.63,.98);color=(warm,warm*rr.uniform(.87,.98),warm*rr.uniform(.73,.92)); grain=rr.uniform(0,.7)
                grid=[];heights=[]
                for s in range(9):
                    t=.025+.95*s/8;w=half*(math.sin(t*math.pi)**.77)*(1.15-.26*t)
                    row=[]
                    for q in (-1.,-.32,0.,.37,1.):
                        center=np.array([x,z])+u*(t-.5)*length+v*((t-.5)**2-.07)*length*bend
                        p=center+v*q*w*(1.+.1*math.sin(5*t+grain))
                        lift=.0007+abs(q)*w*fold+length*.12*(abs(2*t-1)**3)+.003*q*math.sin(4*t)
                        lift=max(lift,.0007);h=surface(*p)
                        row.append(meshes['leaves'].vertex((p[0],h+lift,p[1]),(.5+q*.47,t),color));heights.append(lift)
                    grid.append(row)
                for s in range(8):
                    for k in range(4):
                        i0,i1=grid[s][k:k+2];i2,i3=grid[s+1][k:k+2]
                        meshes['leaves'].face(i0,i1,i3,True);meshes['leaves'].face(i0,i3,i2,True)
                # The authored midrib touches within a millimetre; tips curl away.
                contacts.append(min(heights));c['folded_leaves']+=1
            # Irregular surface-embedded limestone fragments: two beveled rings and a crown.
            for pebble in range(rr.randint(3,6)):
                x,z=pos(.7);rad=rr.uniform(.017,.061);squash=rr.uniform(.55,.88);rotation=rr.uniform(0,2*math.pi)
                ring=[];steps=9;shape=[rr.uniform(.8,1.12) for k in range(steps)]
                for r,f in [(1.,.0006),(.85,.32),(.48,.66)]:
                    row=[]
                    for k,rn in enumerate(shape):
                        ang=rotation+2*math.pi*k/steps;dx=math.cos(ang)*rad*r*rn;dz=math.sin(ang)*rad*r*rn*squash
                        y=surface(x+dx,z+dz)+(f*rad if r<1 else f)
                        row.append(meshes['chips'].vertex((x+dx,y,z+dz),(dx/.17,dz/.17),(.85,.82,.76)))
                    ring.append(row)
                top=meshes['chips'].vertex((x,surface(x,z)+rad*.79,z),(0,0),(.94,.91,.86))
                for k in range(steps):
                    n=(k+1)%steps
                    for s in range(2):
                        meshes['chips'].face(ring[s][k],ring[s][n],ring[s+1][n],True);meshes['chips'].face(ring[s][k],ring[s+1][n],ring[s+1][k],True)
                    meshes['chips'].face(ring[-1][k],ring[-1][n],top,True)
                c['limestone_fragments']+=1
            # A forked twig drapes along the measured bed; twist breaks the tubular silhouette.
            for twig in range(rr.randint(1,3)):
                x,z=pos(.75);length=rr.uniform(.23,.49);rad=rr.uniform(.005,.011)
                t=rr.uniform(-math.pi,math.pi)
                def branch(x,z,heading,length,radius,nodes):
                    rings=[];p=np.array([x,z]);points=[]
                    for s in range(nodes):
                        f=s/(nodes-1);heading+=rr.uniform(-.22,.22) if s else 0
                        if s:p+=np.array([math.cos(heading),math.sin(heading)])*length/(nodes-1)
                        local_r=radius*(1.-.64*f);base=surface(*p)+local_r*.9
                        points.append((p[0],p[1],heading));v=np.array([-math.sin(heading),math.cos(heading)]);row=[]
                        for k in range(7):
                            phi=2*math.pi*k/7;delta=v*math.cos(phi)*local_r;xx,zz=p+delta
                            row.append(meshes['twigs'].vertex((xx,base+math.sin(phi)*local_r,zz),(k/7,f*2),(.77,.71,.66)))
                        rings.append(row)
                    for s in range(nodes-1):
                        for k in range(7):
                            h=(k+1)%7;i,jj=rings[s][k],rings[s][h];kk,ll=rings[s+1][k],rings[s+1][h]
                            meshes['twigs'].face(i,ll,jj);meshes['twigs'].face(i,kk,ll)
                    for k in range(1,6):
                        meshes['twigs'].face(rings[0][0],rings[0][k],rings[0][k+1])
                        meshes['twigs'].face(rings[-1][0],rings[-1][k+1],rings[-1][k])
                    return points
                points=branch(x,z,t,length,rad,6);xx,zz,h=points[3];branch(xx,zz,h+rr.choice([-1,1])*rr.uniform(.42,1.12),length*.29,rad*.47,4);c['forked_twigs']+=1
        counts[bed.b['name']]=dict(c)
    assert max(contacts)<.00101
    out.mkdir(parents=True,exist_ok=False);assets.mkdir(parents=True)
    new_res=[];new_rows=[];records={}
    for key,mesh in meshes.items():
        p=assets/(mesh.name+'.vmesh');mesh.write(p);mid=uid('mesh/'+mesh.name);sid=uid('visual/'+mesh.name);mat=m['materials'][mats[key]]['id']
        assert 'resource '+mat in world and 'resource '+mid not in world and not any(s.startswith('entity '+sid+' ') for s in world)
        new_res.append(mid);new_rows.append('entity '+sid+' spatial 0 0 0 1 transform 0 0 0 1 1 1 1 resource render_mesh '+mid+' resource render_material '+mat)
        records[key]={'mesh':mid,'source':str(p.relative_to(out)), 'source_sha256':sha(p),'material':mat,'vertices':len(mesh.v),'triangles':len(mesh.faces)}
    assert sum(x['triangles'] for x in records.values())<21000
    # Preserve exact order of all authored rows. Do not modify any existing rows.
    extra=['resource '+x for x in new_res];idx=next(i for i,row in enumerate(world) if row.startswith('region '))
    rows=world[:idx]+extra+world[idx:]+new_rows;fw=out/'stage10_trail_beds.vworld';fw.write_text('\n'.join(rows)+'\n')
    receipt={'schema':'palmetto-stage10-trail-bed-litter-v1','before_world_sha256':sha(a.stage09_world),'after_world_sha256':sha(fw),'new_resources':new_res,'new_rows':new_rows,'objects_by_bed':counts,'geometry':records,'max_leaf_min_ground_gap_m':max(contacts),'texture_bytes_added':0,'new_materials':0,'new_collisions':0,'existing_rows_changed':0,'new_render_entities':3,'native_visual_verified':False}
    (out/'stage10-receipt.json').write_text(json.dumps(receipt,indent=2,sort_keys=True)+'\n')
    print(json.dumps(receipt,indent=2))
if __name__=='__main__':main()
