import importlib.util
import tempfile
import unittest
from datetime import datetime
from pathlib import Path

MODULE_PATH = Path(__file__).resolve().parents[1] / "scripts" / "resource_dir.py"
spec = importlib.util.spec_from_file_location("resource_dir", MODULE_PATH)
resource_dir = importlib.util.module_from_spec(spec)
spec.loader.exec_module(resource_dir)


class ResourceDirectoryTests(unittest.TestCase):
    def test_requested_timestamp_and_original_name(self):
        stamp = datetime(2026, 12, 5, 9, 43)
        self.assertEqual(resource_dir.resource_name("/work/My Game", stamp),
                         "2026-12-05-09-43-My Game")
        self.assertEqual(resource_dir.resource_name("/work/project.zip", stamp),
                         "2026-12-05-09-43-project")

    def test_same_minute_builds_never_overwrite(self):
        stamp = datetime(2026, 12, 5, 9, 43)
        with tempfile.TemporaryDirectory() as tmp:
            first = resource_dir.create_resource_dir("/work/game", tmp, stamp)
            second = resource_dir.create_resource_dir("/work/game", tmp, stamp)
            self.assertEqual(first.name, "2026-12-05-09-43-game")
            self.assertEqual(second.name, "2026-12-05-09-43-game-02")
            self.assertNotEqual(first, second)


if __name__ == "__main__":
    unittest.main()
