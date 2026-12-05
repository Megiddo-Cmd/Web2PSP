import importlib.util
import tempfile
import unittest
from pathlib import Path

SPEC = importlib.util.spec_from_file_location('font_pack', Path(__file__).parents[1] / 'scripts/font_pack.py')
mod = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(mod)

class FontPackTests(unittest.TestCase):
    def test_runtime_string_literals_include_dynamic_canvas_text(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            (root / 'game.js').write_text('ctx.fillText("Arcade Score! 🐰", x, y);', encoding='utf-8')
            chars, emojis = set(), {}
            mod.collect_runtime_literals(root, chars, emojis)
            self.assertTrue({ord(c) for c in 'Arcade Score!'}.issubset(chars))
            self.assertEqual(list(emojis.values()), ['🐰'])

if __name__ == '__main__':
    unittest.main()
