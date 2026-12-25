"""Strict neutral trace contract. Validation alone is not native provenance."""
from __future__ import annotations
import json, math
from pathlib import Path

# scenario IDs are source-fixture semantics, not a hardware input capture.
COUNTS=(300,300,300,430,400)
NAMES=("hop","box","tap","charge","camera_vehicle")
FLAGS=("a","b","y","view","radio_hold","charging","reaction","accepted",
       "jump_accepted","mount_attempted","mount_ok","local_view","attached","supported")
NUMERIC=("charge","strength","jump_speed","vy","car_speed","lt")
POINTS=("actor_position","camera_position","npc_position","npc_velocity")
INTS=("scenario","tick","clock","physics_step","samples","observations","focus","kind","phase",
      "reaction_style","reaction_target","npc_phase","npc2_phase","camera_mode")
KEYS=set(FLAGS+NUMERIC+POINTS+INTS+("radio_program",))
MAX_BYTES=2*1024*1024
class TraceError(ValueError):pass
def require(ok,label):
    if not ok:raise TraceError(label)
def dedup(pairs):
    out={}
    for k,v in pairs:
        require(k not in out,"duplicate JSON key")
        out[k]=v
    return out
def number(v):
    # Arbitrary-width JSON integers can overflow conversion to native float.
    if type(v) not in (float,int):return False
    try:return math.isfinite(v) and abs(v)<=1e12
    except OverflowError:return False
def bits(case,t):
    return dict(a=int((case==0 and t==40) or (case==2 and 50<=t<52) or (case==3 and 50<=t<180)),
                b=int(case==1 and t==50),lt=int(1<=case<=3 and t>=40),
                y=int(case==4 and t in (130,280)),
                view=int(case==4 and t in (70,100,170,250)),
                radio_hold=int(case==4 and 200<=t<220))
def load(path:Path,case:int):
    require(type(case)is int and 0<=case<len(COUNTS),"unknown scenario")
    require(path.is_file() and not path.is_symlink() and 0<path.stat().st_size<=MAX_BYTES,"trace file size/type")
    data=path.read_bytes()
    require(len(data)<=MAX_BYTES and data.endswith(b"\n"),"trace truncated/oversized")
    try:
        rows=[json.loads(line,object_pairs_hook=dedup,parse_constant=lambda _: (_ for _ in ()).throw(TraceError("non-finite JSON"))) for line in data.splitlines()]
    except (UnicodeError,json.JSONDecodeError,RecursionError) as exc:raise TraceError("malformed JSON") from exc
    require(len(rows)==COUNTS[case],"missing/extra trace ticks")
    for t,r in enumerate(rows):
        require(type(r)is dict and set(r)==KEYS,"trace field set")
        require(all(type(r[k])is int and r[k] in(0,1) for k in FLAGS),"binary fields")
        require(all(type(r[k])is int and r[k]>=0 for k in INTS),"integer fields")
        require(all(number(r[k]) for k in NUMERIC),"non-finite numeric field")
        require(all(type(r[k])is list and len(r[k])==3 and all(number(x) for x in r[k]) for k in POINTS),"point field")
        require(r["scenario"]==case and r["tick"]==t and r["samples"]==r["observations"]==1,"tick/input observation mismatch")
        require(r["physics_step"]==t+1 and abs(r["clock"]-(t+1)*1_000_000/120)<=2,"not actual 120Hz world/physics progression contract")
        require(all(r[k]==v for k,v in bits(case,t).items()),"input trace drift")
        require(r["focus"]<=8 and r["kind"]<=2 and r["phase"]<=3 and r["npc_phase"]<=4 and r["npc2_phase"]<=4 and r["camera_mode"]<=1,"unknown state")
        require(0<=r["charge"]<=1 and 0<=r["strength"]<=1 and r["jump_speed"]>=0,"out of range state")
        require(r["radio_program"] is None,"unexpected neutral radio media")
        require(not r["accepted"] or (r["reaction"] and r["reaction_target"]==1),"unobserved accepted reaction/target")
        require(not r["mount_ok"] or r["mount_attempted"],"unobserved mount acceptance")
    return rows
def planar_distance(a,b):return math.hypot(a[0]-b[0],a[2]-b[2])
def speed(p):return math.hypot(p[0],p[2])
def transitions(seq):
    result=[]
    for item in seq:
        if not result or result[-1]!=item:result.append(item)
    return result
def evaluate(rows,case):
    accepted=[r for r in rows if r["accepted"]]
    reactions=[r for r in rows if r["reaction"]]
    require(all(r["npc2_phase"]==0 for r in rows),"unexpected second NPC reaction")
    if case==0:
        require(not accepted and not reactions,"hop triggered comic interaction")
        jumps=[r for r in rows if r["jump_accepted"]]
        require(len(jumps)==1 and 40<=jumps[0]["tick"]<=48,"one accepted hop")
        baseline=rows[39]["actor_position"][1]
        require(any(r["vy"]>0.5 and not r["supported"] for r in rows[40:120]),"actual rising capsule missing")
        require(max(r["actor_position"][1] for r in rows[40:150])>baseline+0.18,"actual air displacement missing")
        require(any(r["vy"]< -0.2 and not r["supported"] for r in rows[41:200]),"actual falling capsule missing")
        require(all(r["supported"] and abs(r["vy"])<0.15 for r in rows[-15:]),"actual land/recover missing")
    elif 1<=case<=3:
        require(not any(r["jump_accepted"] for r in rows),"focused input incorrectly hopped")
        require(any(r["focus"]==1 for r in rows[40:50]),"LT focus not observed")
        require(len(accepted)==len(reactions)==1,"expected one observed accepted reaction")
        hit=accepted[0]
        initial=4 if case==3 else 1
        require(hit["kind"]==(1 if case==1 else 2) and hit["phase"]==2 and hit["reaction_style"]==case-1,"wrong accent/style")
        lo,hi={1:(54,70),2:(56,76),3:(188,205)}[case]
        require(lo<=hit["tick"]<=hi,"wrong accent timing")
        require(hit["npc_phase"]==initial,"actual NPC reaction state missing")
        phases=transitions([r["npc_phase"] for r in rows])
        require(phases==[0,initial,2,3,0],"NPC stagger/recoil -> flee -> recover -> normal missing or repeated")
        require(not any(r["npc_phase"]!=0 for r in rows[:lo]),"NPC reacted before input")
        fleeing=[r for r in rows if r["npc_phase"]==2]
        require(any(speed(r["npc_velocity"])>0.2 for r in fleeing),"NPC never physically moved")
        require(max(planar_distance(rows[hit["tick"]]["npc_position"],r["npc_position"]) for r in fleeing)>0.10,"NPC displacement missing")
        require(all(speed(r["npc_velocity"])<0.15 for r in rows[-15:]),"NPC not settled after recover")
        if case==1:
            require(not any(r["charging"] for r in rows),"B entered charge")
        elif case==2:
            require(any(r["charging"] for r in rows[50:52]) and hit["strength"]<0.4,"quick tap missing")
        else:
            require(all(not r["reaction"] and not r["accepted"] and r["charging"] for r in rows[55:180]),"held charge fired/repeated")
            require(max(r["charge"] for r in rows[50:180])>=0.95 and hit["strength"]>=0.8,"held/released charge missing")
    else:
        require(not accepted and not reactions and not any(r["jump_accepted"] for r in rows),"vehicle/camera context fired wrong action")
        require(all(not r["attached"] for r in rows[:130]),"premature mount")
        require(all(r["attached"] for r in rows[132:280]),"actual carrier attachment not maintained")
        require(all(not r["attached"] for r in rows[283:]),"actual exit not observed")
        require(sum(r["mount_attempted"] for r in rows)==sum(r["mount_ok"] for r in rows)==2,"mount command acceptance missing")
        require(all(r["camera_mode"]==r["local_view"]==1 for r in rows[75:95]),"real first-person on foot missing")
        require(all(r["camera_mode"]==r["local_view"]==0 for r in rows[105:125]),"third-person mode missing")
        require(all(r["camera_mode"]==r["local_view"]==1 for r in rows[175:245]),"real carrier first-person missing")
        require(all(r["camera_mode"]==r["local_view"]==0 for r in rows[255:275]),"carrier chase camera missing")
        require(planar_distance(rows[110]["actor_position"],rows[110]["camera_position"])>0.5,"chase camera pose not distinct")
        require(all(r["radio_program"] is None for r in rows[199:222]),"neutral selector fabricated radio")
    return {"scenario":NAMES[case],"ticks":len(rows),"contract":"MATCH","native_provenance":False}
def check(paths):
    require(len(paths)==len(COUNTS),"all scenarios required")
    return [evaluate(load(Path(p),i),i) for i,p in enumerate(paths)]
