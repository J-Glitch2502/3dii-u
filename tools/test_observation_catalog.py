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


if __name__=='__main__':unittest.main()
