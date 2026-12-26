"""Portable catalog inventory and build integration regressions; synthetic data."""
from pathlib import Path
import hashlib, importlib.util, json, struct, sys, tempfile, unittest, shutil
from types import SimpleNamespace
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parent))
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'builder'))
import observation_catalog as catalog
import fragment_neighborhood
import tev_to_log


def inventory(root, files):
    directory=catalog.directory(root);entries={}
    for name,data in files.items():
        p=directory/name;p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(data)
        entries[name]=dict(bytes=len(data),sha256=hashlib.sha256(data).hexdigest())
    (directory/'manifest.json').write_text(json.dumps(dict(version=1,files=entries)))


class CatalogTests(unittest.TestCase):
    def test_missing_changed_and_path_traversal_fail(self):
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);name='games/a/shader_logs/fs_log.bin'
            with self.assertRaises(ValueError):catalog.validate(root)
            inventory(root,{name:struct.pack('<II',4,1024)})
            self.assertEqual(len(catalog.validate(root)['files']),1)
            p=catalog.directory(root)/name;p.write_bytes(struct.pack('<II',4,1026))
            with self.assertRaisesRegex(ValueError,'missing or changed'):catalog.validate(root)
            p.unlink()
            with self.assertRaises(ValueError):catalog.validate(root)
            m=catalog.directory(root)/'manifest.json';m.write_text(json.dumps(dict(version=1,files={'games/../shader_logs/x.bin':{}})))
            with self.assertRaisesRegex(ValueError,'Invalid shader observation path'):catalog.validate(root)

    def test_staging_preserves_local_data_and_prediction_identity(self):
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);data=struct.pack('<II',4,1024)
            inventory(root, {
                'games/a/shader_logs/fs_log.bin': data,
                'games/a/shader_logs/confirmed.bin': data,
                'games/a/shader_logs/compile_only_changed_fs.bin': data,
                'games/a/shader_logs/compile_only_fs_log.bin': data,
            })
            logs=root/'dump/shader_logs';logs.mkdir(parents=True);(logs/'fs_log.bin').write_bytes(b'private')
            edited = logs / 'catalog_changed_fs.bin'
            edited.write_bytes(b'custom')
            catalog.stage_own(root,'a',logs)
            self.assertEqual((logs/'fs_log.bin').read_bytes(),b'private')
            self.assertEqual((logs/'catalog_fs_log.bin').read_bytes(),data)
            self.assertEqual((logs/'preserved_catalog_confirmed.bin').read_bytes(),data)
            self.assertEqual(edited.read_bytes(), b'custom')

    def test_source_build_uses_catalog_without_ignored_games_folder(self):
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);data=struct.pack('<II',4,1024)
            capture = 'compile_only_console_fs.bin'
            inventory(root, {
                'games/a/shader_logs/fs_log.bin': data,
                'games/b/shader_logs/shared_fs.bin': data,
                f'games/a/shader_logs/{capture}': data,
                f'games/b/shader_logs/{capture}': data,
            })
            source=Path(__file__).resolve().parent/'win/build3ds.py'
            shutil.copyfile(source.parent.parent/'fs_variants.py',root/'tools/fs_variants.py')
            spec=importlib.util.spec_from_file_location('catalog_test_build3ds',source);b=importlib.util.module_from_spec(spec);spec.loader.exec_module(b)
            g=SimpleNamespace(dir=str(root/'dump'),name='a_v1024',observation_slug='a')
            b.ROOT=str(root);b.WORK=str(root/'work')
            logs = Path(g.dir) / 'shader_logs'
            logs.mkdir(parents=True)
            previous = [logs / 'catalog_console_fs.bin', logs / 'other_catalog_b_console_fs.bin']
            for path in previous:
                path.write_bytes(data)
            raw_log = logs / 'console_fs.bin'
            raw_log.write_bytes(struct.pack('<II', 4, 1026))
            with (patch.object(b, 'run', return_value=SimpleNamespace(stdout='', returncode=0)) as run,
                  patch.object(fragment_neighborhood, 'write', wraps=fragment_neighborhood.write) as neighborhood):
                b.prepare_logs(g,'unused-generator')
            self.assertFalse(any(path.exists() for path in previous))
            self.assertEqual(raw_log.read_bytes(), struct.pack('<II', 4, 1026))
            self.assertEqual((logs/'catalog_fs_log.bin').read_bytes(),data)
            self.assertEqual((logs/'other_catalog_b_shared_fs.bin').read_bytes(),data)
            self.assertEqual((logs/f'catalog_{capture}').read_bytes(), data)
            self.assertFalse((logs/f'other_catalog_b_{capture}').exists())
            prediction_paths = run.call_args.args[0][5:]
            own_predictions = {'catalog_fs_log.bin', raw_log.name}
            self.assertEqual({Path(f).name for f in prediction_paths}, own_predictions | {'other_catalog_b_shared_fs.bin'})
            self.assertEqual({Path(f).name for f in neighborhood.call_args.args[1]}, own_predictions)
            with (patch.object(sys, 'argv', ['tev_to_log.py', g.dir]),
                  patch.object(tev_to_log, 'records', wraps=tev_to_log.records) as records):
                tev_to_log.main()
            self.assertEqual({Path(c.args[0]).name for c in records.call_args_list}, own_predictions)
            self.assertFalse((root/'games').exists())
            (catalog.directory(root)/'games/b/shader_logs/shared_fs.bin').unlink()
            with patch.object(b,'run') as run:
                with self.assertRaises(ValueError):b.prepare_logs(g,'unused')
                run.assert_not_called()

    def test_engine_siblings_become_own_fragment_logs(self):
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);state=struct.pack('<II',4,1024);tagged=b'FS  '+struct.pack('<II',4,1026)
            vertex=b'VS  '+struct.pack('<3I',0,1,1)+bytes(8)+bytes(56)
            inventory(root, {
                'games/sib/shader_logs/cemu_1.bin': state,
                'games/sib/shader_logs/misses.bin': tagged+state,
                'games/sib/shader_logs/run.bin': vertex+state,           # another game's vertex programs stay where they are
                'games/sib/shader_logs/variants.bin': state,             # a guess, not what a run met
                'games/sib/shader_logs/preserved_fs.bin': state,
                'games/sib/shader_logs/compile_only_console_fs.bin': state,
                'games/sib/shader_logs/cemu_1.vsf': b'fingerprints',
                'games/lone/shader_logs/fs_log.bin': state,
            })
            self.assertTrue(catalog.fragment_only(state) and catalog.fragment_only(tagged+state))
            for bad in (b'',vertex+state,state[:-1],struct.pack('<II',6,1),struct.pack('<I',0)):
                self.assertFalse(catalog.fragment_only(bad))
            logs=root/'dump/shader_logs'
            with patch.dict(catalog.ENGINE_SIBLINGS,{'a':('sib','absent')},clear=True):
                self.assertEqual(catalog.stage_siblings(root,'lone',logs),[])
                self.assertFalse(logs.exists())
                self.assertEqual(catalog.stage_siblings(root,'a',logs),['catalog_sibling_sib_cemu_1.bin','catalog_sibling_sib_misses.bin'])
                self.assertEqual(sorted(f.name for f in logs.iterdir()),['catalog_sibling_sib_cemu_1.bin','catalog_sibling_sib_misses.bin'])
                self.assertEqual((logs/'catalog_sibling_sib_misses.bin').read_bytes(),tagged+state)
                private=struct.pack('<II',4,1028)
                (logs/'catalog_sibling_gone_old.bin').write_bytes(state);(logs/'fs_log.bin').write_bytes(private)
                catalog.stage_siblings(root,'a',logs)
                self.assertFalse((logs/'catalog_sibling_gone_old.bin').exists())
                self.assertEqual((logs/'fs_log.bin').read_bytes(),private)
                # the build: the siblings' states are the game's own for every prediction, and a cold build's are withdrawn
                source=Path(__file__).resolve().parent/'win/build3ds.py'
                shutil.copyfile(source.parent.parent/'fs_variants.py',root/'tools/fs_variants.py')
                spec=importlib.util.spec_from_file_location('catalog_test_build3ds_siblings',source);b=importlib.util.module_from_spec(spec);spec.loader.exec_module(b)
                b.ROOT=str(root);b.WORK=str(root/'work')
                g=SimpleNamespace(dir=str(root/'dump'),name='a_v1024',observation_slug='a')
                with (patch.object(b,'run',return_value=SimpleNamespace(stdout='',returncode=0)) as run,
                      patch.object(fragment_neighborhood,'write',wraps=fragment_neighborhood.write) as neighborhood):
                    b.prepare_logs(g,'unused-generator')
                own={'catalog_sibling_sib_cemu_1.bin','catalog_sibling_sib_misses.bin','fs_log.bin'}
                self.assertEqual({Path(f).name for f in neighborhood.call_args.args[1]},own)
                self.assertTrue(own<={Path(f).name for f in run.call_args.args[0][5:]})
                g.skip_catalog=True
                with patch.object(b,'run',return_value=SimpleNamespace(stdout='',returncode=0)):
                    b.prepare_logs(g,'unused-generator')
                self.assertEqual([f.name for f in logs.glob('catalog_sibling_*')],[])

    def test_sun_and_moon_take_the_ultra_games_observations(self):
        root=Path(__file__).resolve().parents[1]
        catalog.validate(root)
        for slug in ('g_bnda','g_bnea'):
            self.assertEqual(catalog.ENGINE_SIBLINGS[slug],('g_a2aa','g_a2ba'))
        with tempfile.TemporaryDirectory() as t:
            staged=catalog.stage_siblings(root,'g_bnda',Path(t)/'logs')
            self.assertGreaterEqual(len(staged),60)
            self.assertTrue(all(catalog.fragment_only((Path(t)/'logs'/name).read_bytes()) for name in staged))
            self.assertEqual(catalog.stage_siblings(root,'g_a2ba',Path(t)/'ultra'),[])  # the Ultra games' builds are as they were


if __name__=='__main__':unittest.main()
