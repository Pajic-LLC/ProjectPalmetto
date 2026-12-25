import contextlib, hashlib, io, json, pathlib, tempfile, unittest, uuid
import stage_neutral as s
class Stage(unittest.TestCase):
    def test_generated_fixture_roles_and_meshes(self):
        files,roles=s.fixture();self.assertEqual(len(set(roles.values())),7)
        self.assertTrue(all(uuid.UUID(id).version==5 for id in roles.values()))
        world=files['assets/worlds/neutral.vworld'];self.assertIn('vice-world-source 1',world)
        self.assertTrue(all(f'entity {v} ' in world for v in roles.values()))
        for path,mesh in files.items():
            if path.endswith('.vmesh'):
                self.assertEqual(mesh.count('\nvertex '),24);self.assertEqual(mesh.count('\ntriangle '),12)
        self.assertIn('player-character',json.loads(files['neutral-role-receipt.json'])['roles'])
        self.assertFalse(json.loads(files['neutral-role-receipt.json'])['native_ready'])
    def test_stages_original_files_and_rejects_overwrite(self):
        with tempfile.TemporaryDirectory() as d:
            out=pathlib.Path(d)/'stage'
            with contextlib.redirect_stdout(io.StringIO()):s.stage(out)
            self.assertTrue((out/'palmetto-neutral.viceproj').is_file())
            self.assertFalse((out/'vice.lock.json').exists());self.assertFalse((out/'game/palmetto_local_pad_provider.hpp').exists())
            for name in s.SOURCE_FILES:self.assertEqual(hashlib.sha256((out/name).read_bytes()).digest(),hashlib.sha256((s.REPO/name).read_bytes()).digest())
            with self.assertRaises(ValueError):s.stage(out)
    def test_normal_stage_radio_include_closure(self):
        with tempfile.TemporaryDirectory() as d:
            out=pathlib.Path(d)/'stage'
            with contextlib.redirect_stdout(io.StringIO()):s.stage(out)
            for name in ('radio.hpp','radio_display.hpp','local_radio_provider.hpp','local_radio_session.hpp'):
                path=pathlib.Path('game/palmetto')/name
                self.assertTrue((out/path).is_file())
                self.assertEqual((out/path).read_bytes(),(s.REPO/path).read_bytes())
            self.assertFalse((out/'game/palmetto_local_pad_provider.hpp').exists())
            self.assertFalse((out/'game/private_local_radio_bindings.hpp').exists())
    def test_provider_wrong_hash_refuses_before_output(self):
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d)/'pad.hpp';p.write_text('not reviewed');out=pathlib.Path(d)/'stage'
            with self.assertRaises(ValueError):s.stage(out,p)
            self.assertFalse(out.exists())
    def test_provider_exact_external_reference_not_copy(self):
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d)/'pad.hpp';body=b'// synthetic reviewed header';p.write_bytes(body);out=pathlib.Path(d)/'stage'
            with patch.object(s,'PAD_BLOB',s.blob_hash(body)),contextlib.redirect_stdout(io.StringIO()):s.stage(out,p)
            wrapper=(out/'game/palmetto_local_pad_provider.hpp').read_text()
            self.assertIn('crashout_radio_native::poll()',wrapper);self.assertNotIn(body.decode(),wrapper)
            self.assertFalse((out/'game/pad.hpp').exists())
if __name__=='__main__':unittest.main()
