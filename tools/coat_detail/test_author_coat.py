"""Synthetic tests for the optional source-only coat authoring tool."""
import hashlib
from pathlib import Path
import tempfile
import unittest
import numpy as np
from author_coat import angles, author, field, load_ppm, mip, source_file

class CoatAuthoringTests(unittest.TestCase):
    def test_directional_field_is_deterministic(self):
        for group in (1,2):
            a,b=field(group),field(group)
            self.assertEqual(len(a),14)
            for x,y in zip(a,b):
                np.testing.assert_array_equal(x[0],y[0])
                self.assertEqual(x[1:],y[1:])
            direction=np.array([0,-.68,-.73] if group==1 else [0,-.48,-.88])
            direction/=np.linalg.norm(direction)
            # Across-coat frequency dominates longitudinal frequency.
            for k,amp,phase in a:
                along=abs(k@direction)
                cross=np.linalg.norm(k-direction*(k@direction))
                self.assertGreater(cross,2*along)
                self.assertLess(amp,.0004)
                self.assertGreaterEqual(phase,0.)

    def test_linear_normal_filter(self):
        a=np.zeros((2,2,3),np.uint8)
        a[:,:]=[128,128,255]
        a[0,0]=[156,128,252]
        a[1,1]=[100,128,252]
        d=mip(a)
        self.assertEqual(d.shape,(1,1,3))
        self.assertLess(float(angles(d)[0,0]),1.)

    def test_exact_ppm_and_bad_kind(self):
        with tempfile.TemporaryDirectory() as d:
            f=Path(d)/"normal.ppm";b=bytes([129,127,255,100,140,252])
            f.write_bytes(b"P6\n2 1\n255\n"+b)
            self.assertEqual(load_ppm(f).tobytes(),b)
            f.write_bytes(b"P3\n2 1\n255\n")
            with self.assertRaises(ValueError):load_ppm(f)

    def test_private_input_preimages_and_paths(self):
        with tempfile.TemporaryDirectory() as d:
            source=Path(d);f=source/"sample";f.write_bytes(b"data")
            manifest={"normal":{"path":"sample","sha256":hashlib.sha256(b"data").hexdigest()}}
            self.assertEqual(source_file(source,manifest,"normal"),f.resolve())
            f.write_bytes(b"other")
            with self.assertRaises(ValueError):source_file(source,manifest,"normal")
            manifest["normal"]["path"]="../sample"
            with self.assertRaises(ValueError):source_file(source,manifest,"normal")

    def test_never_replaces_existing_output(self):
        with tempfile.TemporaryDirectory() as d:
            source=Path(d)/"input";out=Path(d)/"output";out.mkdir()
            (out/"sentinel").write_bytes(b"owner")
            with self.assertRaises(FileExistsError):author(source,out,{})
            self.assertEqual((out/"sentinel").read_bytes(),b"owner")
            self.assertEqual(len(list(out.iterdir())),1)
if __name__=="__main__":unittest.main()
