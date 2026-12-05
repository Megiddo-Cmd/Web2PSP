import importlib.util
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).parents[1]
SPEC = importlib.util.spec_from_file_location('bundle_project', ROOT / 'scripts/bundle_project.py')
mod = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(mod)


class ProjectBundleTests(unittest.TestCase):
    def test_all_project_files_are_archived_with_manifest_and_assembly(self):
        with tempfile.TemporaryDirectory() as temp:
            project = Path(temp) / 'web'
            (project / 'css').mkdir(parents=True)
            (project / 'js').mkdir()
            (project / 'images').mkdir()
            (project / 'index.html').write_text('<link href="css/game.css"><script src="js/game.js"></script>')
            (project / 'css' / 'game.css').write_text('body{color:red}')
            (project / 'js' / 'game.js').write_text('startGame()')
            (project / 'images' / 'sprite.bin').write_bytes(bytes([0, 255]) + b'asset')
            (project / '.git').mkdir()
            (project / '.git' / 'secret').write_text('not included')
            (project / 'node_modules').mkdir()
            (project / 'node_modules' / 'large.js').write_text('not included')
            archive = Path(temp) / 'build' / 'project.bundle.zip'
            assembly = Path(temp) / 'build' / 'project_bundle.S'
            count, size = mod.create_bundle(project, archive, assembly)
            self.assertEqual(count, 4)
            self.assertGreater(size, 0)
            with zipfile.ZipFile(archive) as zf:
                names = set(zf.namelist())
                self.assertTrue({'index.html', 'css/game.css', 'js/game.js', 'images/sprite.bin', '__web2psp__/input-mapper.js', '__web2psp__/manifest.json'}.issubset(names))
                self.assertIn('convertInput', zf.read('__web2psp__/input-mapper.js').decode('utf-8'))
                self.assertNotIn('.git/secret', names)
                self.assertNotIn('node_modules/large.js', names)
                self.assertEqual(zf.read('images/sprite.bin'), bytes([0, 255]) + b'asset')
            self.assertIn('.incbin "project.bundle.zip"', assembly.read_text())

    def test_bundle_is_deterministic(self):
        with tempfile.TemporaryDirectory() as temp:
            project = Path(temp) / 'web'
            project.mkdir()
            (project / 'index.html').write_text('hello')
            first = Path(temp) / 'one.zip'
            second = Path(temp) / 'two.zip'
            mod.create_bundle(project, first, Path(temp) / 'one.S')
            mod.create_bundle(project, second, Path(temp) / 'two.S')
            self.assertEqual(first.read_bytes(), second.read_bytes())

    def test_server_directory_can_be_excluded_from_bundle(self):
        with tempfile.TemporaryDirectory() as temp:
            project = Path(temp) / 'web'
            (project / 'server').mkdir(parents=True)
            (project / 'index.html').write_text('<p>offline</p>')
            (project / 'server' / 'main.js').write_text('startServer()')
            archive = Path(temp) / 'no-server.zip'
            mod.create_bundle(project, archive, Path(temp) / 'bundle.S', include_server=False)
            with zipfile.ZipFile(archive) as zf:
                self.assertIn('index.html', zf.namelist())
                self.assertNotIn('server/main.js', zf.namelist())

    def test_runtime_namespace_is_reserved(self):
        with tempfile.TemporaryDirectory() as temp:
            project = Path(temp) / 'web'
            (project / '__web2psp__').mkdir(parents=True)
            (project / '__web2psp__' / 'input-mapper.js').write_text('user code')
            with self.assertRaises(ValueError):
                mod.create_bundle(project, Path(temp) / 'bundle.zip', Path(temp) / 'bundle.S')


if __name__ == '__main__':
    unittest.main()
