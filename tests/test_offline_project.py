import importlib.util
import json
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).parents[1]
SPEC = importlib.util.spec_from_file_location('check_offline_project', ROOT / 'scripts/check_offline_project.py')
mod = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(mod)


class OfflineProjectTests(unittest.TestCase):
    def make_project(self, root: Path) -> Path:
        project = root / 'web'
        project.mkdir()
        (project / 'index.html').write_text('<script src="app.js"></script>', encoding='utf-8')
        (project / 'app.js').write_text('startGame();', encoding='utf-8')
        return project

    def test_client_only_local_project_passes(self):
        with tempfile.TemporaryDirectory() as temp:
            project = self.make_project(Path(temp))
            self.assertEqual(mod.validate_project(project), [])

    def test_server_directory_is_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            project = self.make_project(Path(temp))
            (project / 'server').mkdir()
            errors = mod.validate_project(project)
            self.assertTrue(any('server/' in error for error in errors))

    def test_websocket_api_reference_is_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            project = self.make_project(Path(temp))
            (project / 'app.js').write_text('const socket = new WebSocket("wss://example.test");', encoding='utf-8')
            errors = mod.validate_project(project)
            self.assertTrue(any('WebSocket reference' in error for error in errors))

    def test_websocket_dependency_is_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            project = self.make_project(Path(temp))
            (project / 'package.json').write_text(
                json.dumps({'dependencies': {'socket.io-client': '^4.0.0'}}), encoding='utf-8'
            )
            errors = mod.validate_project(project)
            self.assertTrue(any('WebSocket dependency' in error for error in errors))

    def test_remote_script_is_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            project = self.make_project(Path(temp))
            (project / 'index.html').write_text(
                '<script src="https://cdn.example.test/app.js"></script>', encoding='utf-8'
            )
            errors = mod.validate_project(project)
            self.assertTrue(any('Remote/CDN script' in error for error in errors))


if __name__ == '__main__':
    unittest.main()
