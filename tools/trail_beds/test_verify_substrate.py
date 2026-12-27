import tempfile
import unittest
from pathlib import Path

from verify_substrate import BED_MESHES, verify

class SubstrateTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        p = Path(self.tmp.name)
        self.ref, self.live = p / "reference", p / "live"
        self.ref.mkdir()
        self.live.mkdir()
        (self.live / "meshes").mkdir()
        for n, name in enumerate(BED_MESHES):
            b = bytes([n, 0, 19, 21])
            (self.ref / name).write_bytes(b)
            (self.live / "meshes" / name).write_bytes(b)

    def test_exact_meshes(self):
        self.assertEqual(len(verify(self.live, self.ref)), 4)

    def test_changed_mesh_refuses(self):
        (self.live / "meshes" / BED_MESHES[0]).write_bytes(b"changed")
        with self.assertRaises(ValueError):
            verify(self.live, self.ref)

    def test_missing_mesh_refuses(self):
        (self.live / "meshes" / BED_MESHES[1]).unlink()
        with self.assertRaises(ValueError):
            verify(self.live, self.ref)

    def test_duplicate_identity_refuses(self):
        (self.live / BED_MESHES[2]).write_bytes(b"duplicate")
        with self.assertRaises(ValueError):
            verify(self.live, self.ref)

    def test_escaping_alias_refuses(self):
        f = self.live / "meshes" / BED_MESHES[3]
        f.unlink()
        f.symlink_to(self.ref / BED_MESHES[3])
        with self.assertRaises(ValueError):
            verify(self.live, self.ref)

if __name__ == "__main__":
    unittest.main()
