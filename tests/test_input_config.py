import importlib.util
import json
import tempfile
import unittest
from pathlib import Path
ROOT=Path(__file__).parents[1]
SPEC=importlib.util.spec_from_file_location('input_config',ROOT/'scripts/input_config.py')
MODULE=importlib.util.module_from_spec(SPEC);SPEC.loader.exec_module(MODULE)
class InputConfigTests(unittest.TestCase):
    def test_example_covers_all_controls_and_emits_literal_keys(self):
        data=MODULE.parse_config(ROOT/'input.json.example')
        self.assertEqual({x['button'] for x in data['bindings']},{'cross','circle','square','triangle','up','down','left','right','l','r','start','select'})
        text=MODULE.render_header(data)
        self.assertIn('PSP_CTRL_SQUARE',text);self.assertIn('PSP_CTRL_TRIANGLE',text)
        self.assertIn('p->analog_right_key',text);self.assertIn('INPUT_KEY_PAGE_UP',text)
        self.assertIn('key_name',text)
    def test_custom_arbitrary_key(self):
        cfg={'analog_deadzone':24,'pointer_click':'none','analog':{'up':'i','down':'k','left':'j','right':'l'},'bindings':[{'button':'triangle','key':' ','semantic':'none'}]}
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'input.json';p.write_text(json.dumps(cfg))
            data=MODULE.parse_config(p);text=MODULE.render_header(data)
            self.assertIn('p->analog_deadzone = 24;',text)
            self.assertIn('p->pointer_click_mask = 0;',text)
            self.assertIn('PSP_CTRL_TRIANGLE',text);self.assertIn('INPUT_KEY_NONE',text)
    def test_invalid_mapping_rejected(self):
        cfg={'analog_deadzone':18,'pointer_click':'cross','analog':{'up':'ArrowUp','down':'ArrowDown','left':'ArrowLeft','right':'ArrowRight'},'bindings':[{'button':'cross','key':'z','semantic':'action'},{'button':'cross','key':'x','semantic':'cancel'}]}
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'input.json';p.write_text(json.dumps(cfg))
            with self.assertRaises(ValueError):MODULE.parse_config(p)
            cfg['bindings']=[];cfg['analog_deadzone']=128;p.write_text(json.dumps(cfg))
            with self.assertRaises(ValueError):MODULE.parse_config(p)
            cfg['analog_deadzone']=0;cfg['analog']['left']='x'*16;p.write_text(json.dumps(cfg))
            with self.assertRaises(ValueError):MODULE.parse_config(p)
if __name__=='__main__':unittest.main()
