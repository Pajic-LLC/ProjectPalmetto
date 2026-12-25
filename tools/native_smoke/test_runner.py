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
                tag=n.DECLARED_TAGS.get(key,commit)
                p.write_text(f'FetchContent_Declare({key} GIT_REPOSITORY "https://github.com/{origin}.git" GIT_TAG "{tag}")')
            self.assertEqual(set(n.verify_dependency_declarations(root)),set(n.DEP_DECLARATIONS.values()))
            p.write_text(p.read_text().replace(tag,"main"))
            with self.assertRaisesRegex(n.Blocked,"identity changed"):n.verify_dependency_declarations(root)
    def test_explicit_dependencies_with_exact_sources(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            for _,folder,_,_ in n.DEPS:(root/folder).mkdir()
            with patch.object(n,"exact_repo",side_effect=lambda path,commit,origin:{"revision":commit,"tree":"f"*40}), \
                 patch.object(n,"git",side_effect=["tag",dict((key,rev) for key,_,_,rev in n.DEPS)["CGLTF"]]):
                result=n.dependency_sources(root)
                self.assertEqual(set(result),{x[0] for x in n.DEPS})
                self.assertEqual(result["CGLTF"]["identity"]["declared_tag_object"],n.ANNOTATED_TAGS["CGLTF"])
    def test_annotated_cgltf_tag_type_and_peel(self):
        tag=n.ANNOTATED_TAGS["CGLTF"];commit=dict((k,r) for k,_,_,r in n.DEPS)["CGLTF"]
        self.assertNotEqual(tag,commit)
        with patch.object(n,"git",side_effect=["tag",commit]) as g:
            self.assertEqual(n.exact_annotated_tag(Path("."),tag,commit),tag)
            self.assertEqual(g.call_args_list[0].args[1:],("cat-file","-t",tag))
            self.assertEqual(g.call_args_list[1].args[1:],("rev-parse","--verify",tag+"^{commit}"))
        with patch.object(n,"git",return_value="commit"):
            with self.assertRaisesRegex(n.Blocked,"object type mismatch"):
                n.exact_annotated_tag(Path("."),tag,commit)
        with patch.object(n,"git",side_effect=["tag","a"*40]):
            with self.assertRaisesRegex(n.Blocked,"peel mismatch"):
                n.exact_annotated_tag(Path("."),tag,commit)
    def test_declared_tag_cannot_be_replaced_with_peeled_revision(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            for key,_,origin,commit in n.DEPS:
                p=root/n.DEP_DECLARATIONS[key];p.parent.mkdir(parents=True,exist_ok=True)
                tag=n.DECLARED_TAGS.get(key,commit) if key!="CGLTF" else commit
                p.write_text(f'FetchContent_Declare({key} GIT_REPOSITORY "https://github.com/{origin}.git" GIT_TAG "{tag}")')
            with self.assertRaisesRegex(n.Blocked,"identity changed"):n.verify_dependency_declarations(root)
    def test_cgltf_head_must_match_peeled_commit(self):
        commit=dict((k,r) for k,_,_,r in n.DEPS)["CGLTF"]
        with patch.object(n,"git",side_effect=["https://github.com/jkuhlmann/cgltf.git",n.ANNOTATED_TAGS["CGLTF"]]):
            with self.assertRaisesRegex(n.Blocked,"wrong exact source revision"):
                n.exact_repo(Path("."),commit,"jkuhlmann/cgltf")
    def test_explicit_root_alias_is_canonicalized(self):
        with tempfile.TemporaryDirectory() as d:
            parent=Path(d)
            root=parent/"deps";root.mkdir()
            for _,folder,_,_ in n.DEPS:(root/folder).mkdir()
            alias=parent/"alias";alias.symlink_to(root)
            with patch.object(n,"exact_repo",side_effect=lambda path,commit,origin:{"revision":commit,"tree":"f"*40}), \
                 patch.object(n,"git",side_effect=["tag",dict((key,rev) for key,_,_,rev in n.DEPS)["CGLTF"]]):
                result=n.dependency_sources(alias)
                self.assertTrue(all(v["path"].is_relative_to(root.resolve()) for v in result.values()))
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
