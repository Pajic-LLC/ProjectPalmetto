"""Synthetic trace parser/semantic regression tests only; no native evidence."""
import copy,json,tempfile,unittest
from pathlib import Path
import trace_check as tr

def row(c,t):
    r={k:0 for k in tr.FLAGS+tr.NUMERIC+tr.INTS}
    r.update({k:[0,0,0] for k in tr.POINTS})
    r.update(tr.bits(c,t),scenario=c,tick=t,clock=round((t+1)*1e6/120),physics_step=t+1,
             samples=1,observations=1,supported=1,radio_program=None)
    return r

def sample(c):
    rows=[row(c,t) for t in range(tr.COUNTS[c])]
    if c==0:
        rows[40]["jump_accepted"]=1
        for r in rows[41:100]:
            r["supported"]=0;r["vy"]=2 if r["tick"]<70 else -2;r["actor_position"]=[0,0.4,0]
    elif c in(1,2,3):
        a={1:54,2:56,3:188}[c]
        for r in rows[40:]:r["focus"]=1
        if c in(2,3):
            for r in rows[50:52 if c==2 else 180]:
                r["charging"]=1;r["charge"]=max(0,min(1,(r["tick"]-50)/96))
        rows[a].update(accepted=1,reaction=1,reaction_style=c-1,reaction_target=1,phase=2,
                       kind=1 if c==1 else 2,strength={1:.25,2:.02,3:1}[c])
        for r in rows[a:a+18]:r["npc_phase"]=4 if c==3 else 1
        for r in rows[a+18:a+138]:
            r["npc_phase"]=2;r["npc_position"]=[0,0,(r["tick"]-a-18)/120];r["npc_velocity"]=[0,0,1]
        for r in rows[a+138:a+162]:r["npc_phase"]=3
    else:
        for t in(130,280):rows[t].update(mount_attempted=1,mount_ok=1)
        for r in rows[130:280]:r["attached"]=1
        for t in list(range(70,100))+list(range(170,250)):rows[t]["camera_mode"]=rows[t]["local_view"]=1
        rows[110]["camera_position"]=[0,0,-4]
    return rows

class TraceCheck(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.path=Path(self.temp.name)/"trace.jsonl"
    def tearDown(self):self.temp.cleanup()
    def write(self,rows):self.path.write_text("".join(json.dumps(x)+"\n" for x in rows))
    def evaluate(self,c,rows):
        self.write(rows);return tr.evaluate(tr.load(self.path,c),c)
    def rejected(self,c,rows,label):
        with self.assertRaisesRegex(tr.TraceError,label):self.evaluate(c,rows)
    def test_complete_synthetic_contracts(self):
        for c in range(5):
            self.assertFalse(self.evaluate(c,sample(c))["native_provenance"])
    def test_dropped_tick(self):self.rejected(0,sample(0)[:-1],"missing/extra")
    def test_fake_clock(self):
        a=sample(0);a[100]["clock"]=1;self.rejected(0,a,"120Hz")
    def test_duplicate_callback(self):
        a=sample(1);a[50]["samples"]=2;self.rejected(1,a,"observation mismatch")
    def test_duplicate_key(self):
        self.write(sample(0));self.path.write_text(self.path.read_text().replace('"scenario": 0','"scenario": 0, "scenario": 0',1))
        with self.assertRaisesRegex(tr.TraceError,"duplicate JSON"):tr.load(self.path,0)
    def test_no_actual_hop(self):
        a=sample(0)
        for r in a:r["supported"]=1;r["vy"]=0
        self.rejected(0,a,"rising capsule")
    def test_focus_missing(self):
        a=sample(1)
        for r in a:r["focus"]=0
        self.rejected(1,a,"focus not observed")
    def test_npc_no_motion(self):
        a=sample(1)
        for r in a:r["npc_velocity"]=[0,0,0]
        self.rejected(1,a,"never physically moved")
    def test_npc_no_recovery(self):
        a=sample(3)
        for r in a[350:]:r["npc_phase"]=2
        self.rejected(3,a,"recover")
    def test_npc_duplicate(self):
        a=sample(3);a[200].update(accepted=1,reaction=1,reaction_target=1);self.rejected(3,a,"one observed")
    def test_charge_early_fire(self):
        a=sample(3);a[120]["charging"]=0;self.rejected(3,a,"held charge")
    def test_input_drift(self):
        a=sample(2);a[50]["a"]=0;self.rejected(2,a,"input trace drift")
    def test_false_attachment(self):
        a=sample(4);a[200]["attached"]=0;self.rejected(4,a,"attachment not maintained")
    def test_false_camera(self):
        a=sample(4);a[80]["local_view"]=0;self.rejected(4,a,"first-person on foot")
    def test_unapproved_radio(self):
        a=sample(4);a[210]["radio_program"]="unknown";self.rejected(4,a,"unexpected neutral radio")
    def test_bad_numeric(self):
        a=sample(0);a[40]["vy"]=float("nan");self.rejected(0,a,"non-finite JSON")
    def test_oversize_number(self):
        a=sample(0);a[40]["vy"]=10**400;self.rejected(0,a,"non-finite numeric")
    def test_extra_fields(self):
        a=sample(0);a[40]["native_pass"]=True;self.rejected(0,a,"field set")
if __name__=="__main__":unittest.main()
