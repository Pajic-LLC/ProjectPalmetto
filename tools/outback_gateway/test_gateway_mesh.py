import tempfile
from pathlib import Path
import unittest
import numpy as np
from gateway_mesh import Mesh, mesh_assets

class GatewayMeshTests(unittest.TestCase):
    def test_beveled_box_non_degenerate(self):
        m=Mesh("test_wood")
        m.box("cypress",(0,1,0),(.4,2,.5),b=.018)
        self.assertEqual(m.bounds(),[[-.2,0.,-.25],[.2,2.,.25]])
        self.assertGreater(len(m.data["cypress"]),12)
        for tri in m.data["cypress"]:
            ps=np.asarray([v[:3] for v in tri])
            self.assertGreater(np.linalg.norm(np.cross(ps[1]-ps[0],ps[2]-ps[0])),0)
            for v in tri:self.assertAlmostEqual(np.linalg.norm(v[6:9]),1,places=7)

    def test_tapered_bolt_geometry(self):
        m=Mesh("test_bolt")
        m.tube("fastener",(0,0,0),(0,.08,0),.022,.016,n=16)
        self.assertGreater(len(m.data["fastener"]),32)
        self.assertAlmostEqual(m.bounds()[1][1],.08)

    def test_exact_repeat_mesh_source_and_exclusive_output(self):
        mats={"steel":{"id":"01234567-89ab-4cde-8f01-23456789abcd"}}
        shape=Mesh("test_steel")
        shape.box("steel",(0,0,0),(.21,.32,.41),b=.01)
        with tempfile.TemporaryDirectory() as t:
            before=Path(t)/"before";after=Path(t)/"after";before.mkdir();after.mkdir()
            a,b=mesh_assets(before,shape,mats),mesh_assets(after,shape,mats)
            self.assertEqual(a,b)
            f=a["meshes"][0]["source"]
            self.assertEqual((before/"assets"/f).read_bytes(),(after/"assets"/f).read_bytes())
            with self.assertRaises(FileExistsError):mesh_assets(before,shape,mats)
if __name__=="__main__":unittest.main()
