"""Synthetic-only generation, scope and refusal tests. Run with python3 -m unittest discover -s this_dir."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import uuid

TOOL = Path(__file__).with_name("author_trail_beds.py")
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

class TrailBedTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.meshes = self.root / "source"
        self.meshes.mkdir()
        self.world = self.root / "before.vworld"
        self.manifest = self.root / "manifest.json"
        self.out = self.root / "result"
        self.rows = ["vice-world-source 1"]
        self.beds = []
        self.mats = {}
        for key in ("dry_fallen_leaf", "stage06_scan_bark", "limestone"):
            id_ = str(uuid.uuid4())
            self.rows.append("resource " + id_)
            self.mats[key] = {"id": id_}
        self.rows.append("region synthetic")
        self.owner = "owner-only: camera and vehicle sentinel"
        self.rows.append(self.owner)
        for n, name in enumerate(("entry_north", "entry_south", "trail_turn", "canopy_mid")):
            x = n * 20
            folder = self.meshes / ("stage07_outback_planting_" + name)
            folder.mkdir()
            mesh = folder / "synthetic.vmesh"
            mesh.write_text("vertex -5 .30 -5\nvertex 5 .40 -5\nvertex 5 .50 5\n"
                            "vertex -5 .40 5\ntriangle 0 1 2\ntriangle 0 2 3\n")
            id_ = str(uuid.uuid4())
            self.beds.append({"name": name, "center": [x, 0], "rx": 3, "rz": 3,
                              "actual_mesh_source_sha256": digest(mesh), "actual_render_mesh": id_})
            self.rows.append(f"entity {uuid.uuid4()} spatial {x} 0 0 1 transform 0 0 0 1 1 1 1"
                             f" resource render_mesh {id_} resource render_material {self.mats['limestone']['id']}")
        self.world.write_text("\n".join(self.rows) + "\n")
        self.update_manifest()

    def update_manifest(self):
        self.manifest.write_text(json.dumps({"materials": self.mats,
                                             "stage07_spawn_authoring": {"beds": self.beds},
                                             "stage09_material_edges": {"new_world_sha256": digest(self.world)}}))

    def run_tool(self, out=None, flags=()):
        return subprocess.run([sys.executable, *flags, str(TOOL), str(self.manifest),
                               str(self.world), str(self.meshes), str(out or self.out)],
                              check=False, capture_output=True, text=True,
                              env={**os.environ, "PYTHONDONTWRITEBYTECODE": "1"})

    def test_batches_and_unchanged_source(self):
        p = self.run_tool()
        self.assertEqual(p.returncode, 0, p.stderr)
        receipt = json.loads((self.out / "stage10-receipt.json").read_text())
        self.assertEqual((receipt["new_render_entities"], receipt["existing_rows_changed"],
                          receipt["texture_bytes_added"], receipt["new_collisions"]), (3, 0, 0, 0))
        self.assertLessEqual(receipt["max_leaf_min_ground_gap_m"], .00101)
        self.assertEqual(len(receipt["new_resources"]), 3)
        new = set(["resource " + id_ for id_ in receipt["new_resources"]] + receipt["new_rows"])
        recovered = [row for row in (self.out / "stage10_trail_beds.vworld").read_text().splitlines() if row not in new]
        self.assertEqual(recovered, self.rows)
        second = self.root / "repeated"
        self.assertEqual(self.run_tool(second).returncode, 0)
        self.assertEqual((second / "stage10-receipt.json").read_bytes(), (self.out / "stage10-receipt.json").read_bytes())

    def test_mismatched_world(self):
        self.world.write_text(self.world.read_text() + "changed\n")
        self.assertNotEqual(self.run_tool().returncode, 0)
        self.assertFalse(self.out.exists())

    def test_conflicting_mesh(self):
        (next(self.meshes.glob("*/*.vmesh"))).write_text("changed\n")
        self.assertNotEqual(self.run_tool().returncode, 0)
        self.assertFalse(self.out.exists())

    def test_unknown_bed_name(self):
        self.beds[0]["name"] = "unknown"
        self.update_manifest()
        self.assertNotEqual(self.run_tool().returncode, 0)
        self.assertFalse(self.out.exists())

    def test_never_overwrite(self):
        self.out.mkdir()
        (self.out / "sentinel").write_text("original")
        self.assertNotEqual(self.run_tool().returncode, 0)
        self.assertEqual([p.name for p in self.out.iterdir()], ["sentinel"])

    def test_optimized_mode_rejected(self):
        self.assertNotEqual(self.run_tool(flags=("-O",)).returncode, 0)
        self.assertFalse(self.out.exists())

if __name__ == "__main__":
    unittest.main()
