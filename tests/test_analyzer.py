import importlib.util, tempfile, unittest, zipfile, json
from pathlib import Path
SPEC=importlib.util.spec_from_file_location('analyze',Path(__file__).parents[1]/'scripts/analyze.py')
mod=importlib.util.module_from_spec(SPEC); SPEC.loader.exec_module(mod)
class AnalyzerTests(unittest.TestCase):
 def test_zip_traversal_rejected(self):
  with tempfile.TemporaryDirectory() as d:
   z=Path(d)/'bad.zip'; dest=Path(d)/'out'
   with zipfile.ZipFile(z,'w') as f: f.writestr('../escape.txt','no')
   with zipfile.ZipFile(z) as f:
    with self.assertRaises(ValueError): mod.safe_extract(f,dest)
 def test_expected_api_rules(self):
  import re
  text='document.querySelector("#x"); fetch("https://example.com"); localStorage.getItem("x");'
  ids={ident for ident,pat,*_ in mod.RULES if re.search(pat,text,re.I|re.M)}
  self.assertTrue({'dom','network','storage'}.issubset(ids))
 def test_audio_and_microphone_scope(self):
  import re
  text='new AudioContext(); Web2PSP.playAudio("a.mp3"); Web2PSP.captureMicrophone(1); navigator.mediaDevices.getUserMedia({audio:true}); new MediaRecorder(stream);'
  ids={ident for ident,pat,*_ in mod.RULES if re.search(pat,text,re.I|re.M)}
  self.assertTrue({'audio_web','microphone'}.issubset(ids))
  self.assertEqual(next(rule[3] for rule in mod.RULES if rule[0]=='audio_web'),'partial')
  self.assertEqual(next(rule[3] for rule in mod.RULES if rule[0]=='microphone'),'partial')
if __name__=='__main__': unittest.main()
