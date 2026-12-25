"""Portable local provenance/custody unit tests; do not run native engines."""
from pathlib import Path
import tempfile,unittest
from unittest.mock import patch
import run_native as n

class Runner(unittest.TestCase):
    def test_exact_source_and_tree(self):
        commit="a"*40;tree="b"*40
        with patch.object(n,"git",side_effect=["https://github.com/Pajic-LLC/VICE.git",commit,"",tree]):
            self.assertEqual(n.exact_repo(Path("."),commit,"Pajic-LLC/VICE"),{"revision":commit,"tree":tree})
    def test_wrong_origin(self):
        with patch.object(n,"git",return_value="https://github.com/other/VICE"):
            with self.assertRaisesRegex(n.Blocked,"noncanonical"):n.exact_repo(Path("."),"1"*40,"Pajic-LLC/VICE")
    def test_floating_revision(self):
        with self.assertRaisesRegex(n.Blocked,"full exact"):n.exact_repo(Path("."),"main","Pajic-LLC/VICE")
    def test_dirty(self):
        commit="a"*40
        with patch.object(n,"git",side_effect=["git@github.com:Pajic-LLC/VICE.git",commit,"?? file"]):
            with self.assertRaisesRegex(n.Blocked,"dirty"):n.exact_repo(Path("."),commit,"Pajic-LLC/VICE")
    def test_actual_declared_dependency_contract(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            for key,_,origin,commit in n.DEPS:
                p=root/n.DEP_DECLARATIONS[key];p.parent.mkdir(parents=True,exist_ok=True)
                tag="v5.6.0" if key=="JOLTPHYSICS" else commit
                p.write_text(f'FetchContent_Declare({key} GIT_REPOSITORY "https://github.com/{origin}.git" GIT_TAG "{tag}")')
            self.assertEqual(set(n.verify_dependency_declarations(root)),set(n.DEP_DECLARATIONS.values()))
            p.write_text(p.read_text().replace(tag,"main"))
            with self.assertRaisesRegex(n.Blocked,"identity changed"):n.verify_dependency_declarations(root)
    def test_explicit_dependencies_with_exact_sources(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            for _,folder,_,_ in n.DEPS:(root/folder).mkdir()
            with patch.object(n,"exact_repo",side_effect=lambda path,commit,origin:{"revision":commit,"tree":"f"*40}):
                self.assertEqual(set(n.dependency_sources(root)),{x[0] for x in n.DEPS})
    def test_dependency_root_escape(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)/"deps";root.mkdir()
            (root/n.DEPS[0][1]).symlink_to(root.parent)
            with self.assertRaisesRegex(n.Blocked,"escapes"):n.dependency_sources(root)
    def test_stage_hashes_and_symlink_refusal(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)/"stage";root.mkdir();p=root/"source";p.write_text("a")
            before=n.stage_digest(root);p.write_text("b");self.assertNotEqual(before,n.stage_digest(root))
            (root/"link").symlink_to(p)
            with self.assertRaisesRegex(n.Blocked,"symlink"):n.stage_digest(root)
    def test_unknown_mac_memory(self):
        with patch.object(n.subprocess,"check_output",side_effect=["no metric","1"]):
            with self.assertRaisesRegex(n.Blocked,"normal measured"):n.mac_available()
    def test_mac_admission_measurement(self):
        with patch.object(n.subprocess,"check_output",side_effect=["System-wide memory free percentage: 63%","1"]):
            self.assertEqual(n.mac_available(),63)
    def test_critical_mac_pressure(self):
        with patch.object(n.subprocess,"check_output",side_effect=["System-wide memory free percentage: 98%","4"]):
            with self.assertRaisesRegex(n.Blocked,"normal measured"):n.mac_available()
if __name__=="__main__":unittest.main()
