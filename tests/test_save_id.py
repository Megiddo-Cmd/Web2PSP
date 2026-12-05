import importlib.util
import tempfile
import unittest
from pathlib import Path

SPEC = importlib.util.spec_from_file_location('save_id', Path(__file__).parents[1] / 'scripts/save_id.py')
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)

class SaveIdTests(unittest.TestCase):
    def test_stable_and_project_specific(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d); a=root/'a'; b=root/'b'; a.mkdir(); b.mkdir()
            self.assertEqual(MODULE.project_id(a), MODULE.project_id(a))
            self.assertNotEqual(MODULE.project_id(a), MODULE.project_id(b))
    def test_explicit_and_invalid_id(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d); (p/'.web2psp-save-id').write_text('SAMPLE_01')
            self.assertEqual(MODULE.project_id(p), 'SAMPLE_01')
            (p/'.web2psp-save-id').write_text('../escape')
            with self.assertRaises(ValueError): MODULE.project_id(p)

if __name__ == '__main__': unittest.main()
