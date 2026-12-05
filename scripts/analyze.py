#!/usr/bin/env python3
"""Static compatibility analyzer and safe project packager for Web2PSP."""
from __future__ import annotations
import argparse, hashlib, json, re, sys, zipfile
from pathlib import Path, PurePosixPath
from datetime import datetime, timezone

TEXT_EXTS = {'.html','.htm','.css','.js','.mjs','.json','.svg','.xml','.txt'}
ASSET_EXTS = {'.png','.jpg','.jpeg','.gif','.webp','.bmp','.ogg','.mp3','.wav','.woff','.woff2','.ttf','.otf'}
RULES = [
 ('canvas_2d', r'getContext\s*\(\s*[\'"]2d', 'Canvas 2D drawing operations', 'partial', 'Basic primitives can be mapped; full Canvas semantics are not implemented.'),
 ('webgl', r'getContext\s*\(\s*[\'"]webgl', 'WebGL context', 'unsupported', 'No WebGL/GPU shader compatibility layer.'),
 ('dom', r'\bdocument\.(?:querySelector|getElementById|createElement|body)', 'DOM access', 'partial', 'Only the first canvas lookup and document.body textContent/innerText are implemented; general DOM APIs are unavailable.'),
 ('audio_web', r'\b(?:AudioContext|webkitAudioContext|HTMLAudioElement|new\s+Audio\s*\(|Web2PSP\.(?:playWav|playTone|playAudio))', 'Web Audio / HTMLAudioElement', 'partial', 'A small synchronous AudioContext oscillator/gain subset and Web2PSP.playAudio are available; full browser scheduling, streaming, HTMLAudioElement, and arbitrary Web Audio graphs are unsupported.'),
 ('microphone', r'\b(?:getUserMedia|MediaRecorder|AudioWorklet|ScriptProcessorNode|webkitGetUserMedia|Web2PSP\.captureMicrophone)\b', 'Microphone capture / audio input', 'partial', 'Use Web2PSP.captureMicrophone for PSP mono PCM capture where the hardware/accessory works; getUserMedia, MediaRecorder, and browser capture flows are unsupported.'),
 ('storage', r'\blocalStorage\b|\bsessionStorage\b', 'Browser storage', 'partial', 'Storage compatibility requires explicit mapping; arbitrary browser semantics are not guaranteed.'),
 ('network', r'(?:\bfetch\s*\(|\bXMLHttpRequest\b|\bWebSocket\b|\bEventSource\b)', 'Network APIs', 'unsupported', 'Runtime networking is not available.'),
 ('workers', r'\b(?:Worker|SharedWorker|serviceWorker)\b', 'Workers / service workers', 'unsupported', 'No worker execution environment.'),
 ('touch', r'\b(?:TouchEvent|ontouchstart|touchstart|pointerdown)\b', 'Touch / pointer input', 'partial', 'Pointer events are synthesized from configured PSP analog/button input; touch hardware is unavailable.'),
 ('keyboard_mouse', r'\b(?:KeyboardEvent|MouseEvent|onkeydown|onmousedown|addEventListener\s*\(\s*[\'"]key)', 'Keyboard / mouse input', 'partial', 'PSP buttons are exposed as raw pspbuttondown/pspbuttonup events and should be mapped to game actions with Web2PSP.convertInput; PSP-generated keydown/keyup events are not provided.'),
 ('timers', r'\b(?:setTimeout|setInterval|requestAnimationFrame)\s*\(', 'Timers / animation frame', 'partial', 'Bounded callback scheduler is implemented; timing precision and browser callback arguments are not guaranteed.'),
 ('eval', r'\beval\s*\(|new\s+Function\s*\(', 'Dynamic code evaluation', 'unsupported', 'Static analysis cannot validate dynamically generated behavior.'),
 ('module_import', r'^\s*import\s+', 'ES module imports', 'unsupported', 'Bundling and module runtime are not implemented.'),
]

def safe_extract(zf: zipfile.ZipFile, dest: Path):
    root = dest.resolve()
    for info in zf.infolist():
        name = info.filename.replace('\\','/')
        p = PurePosixPath(name)
        if p.is_absolute() or '..' in p.parts or (p.parts and ':' in p.parts[0]):
            raise ValueError(f'Unsafe ZIP entry rejected: {name}')
        target = (dest / Path(*p.parts)).resolve()
        if target != root and root not in target.parents:
            raise ValueError(f'ZIP entry escapes destination: {name}')
        if info.is_dir(): target.mkdir(parents=True, exist_ok=True)
        else:
            target.parent.mkdir(parents=True, exist_ok=True)
            with zf.open(info) as src, target.open('wb') as out:
                out.write(src.read())

def main():
    ap=argparse.ArgumentParser(description='Analyze a web project and produce a compatibility report.')
    ap.add_argument('project', help='project directory or .zip file')
    ap.add_argument('--out', default='output', help='output directory (default: output)')
    args=ap.parse_args(); src=Path(args.project).expanduser().resolve(); out=Path(args.out).expanduser().resolve()
    if not src.exists(): ap.error(f'not found: {src}')
    out.mkdir(parents=True,exist_ok=True); root=src
    if src.is_file():
        if src.suffix.lower()!='.zip': ap.error('input must be a directory or ZIP')
        root=out/'project'; root.mkdir(parents=True,exist_ok=True)
        try:
            with zipfile.ZipFile(src) as zf: safe_extract(zf,root)
        except Exception as e: ap.error(f'cannot safely extract ZIP: {e}')
    files=sorted(p for p in root.rglob('*') if p.is_file() and not any(x in {'.git','node_modules','__pycache__'} for x in p.parts))
    findings=[]; types={}; total=0; refs=[]
    for p in files:
        ext=p.suffix.lower(); types[ext or '[no extension]']=types.get(ext or '[no extension]',0)+1; total+=p.stat().st_size
        if ext in TEXT_EXTS:
            try: text=p.read_text(encoding='utf-8',errors='replace')
            except OSError: continue
            for ident,pat,label,status,note in RULES:
                matches=list(re.finditer(pat,text,re.I|re.M))
                if matches:
                    findings.append({'id':ident,'feature':label,'status':status,'file':str(p.relative_to(root)),'occurrences':len(matches),'note':note})
            refs.extend(re.findall(r'(?:src|href)\s*=\s*[\'"]([^\'"]+)',text,re.I))
    html=[p for p in files if p.suffix.lower() in {'.html','.htm'}]
    externals=sorted({r for r in refs if r.startswith(('http://','https://','//'))})
    risk=any(f['status']=='unsupported' for f in findings)
    report={'tool':'Web2PSP','report_version':1,'generated_utc':datetime.now(timezone.utc).isoformat(),'input':str(src),'project_root':str(root),'summary':{'files':len(files),'bytes':total,'html_entrypoints':[str(p.relative_to(root)) for p in html],'external_references':externals,'finding_count':len(findings),'unsupported_count':sum(f['status']=='unsupported' for f in findings),'partial_count':sum(f['status']=='partial' for f in findings),'overall':'BLOCKED: unsupported browser features detected' if risk else ('REVIEW: partial features detected' if findings else 'NO KNOWN MATCHES (not a guarantee of compatibility)')},'file_types':types,'findings':findings,'limitations':['This scanner is heuristic; absence of a finding does not establish compatibility.','The runtime includes limited Canvas 2D, document.body text, timers, PSP input, and explicit audio/microphone adapters; it does not implement the general browser DOM, event loop, or general web APIs.','WebGL and network resources are not available. Local stylesheets and bundled assets are supported only through the documented bounded runtime subset.','All unsupported APIs must be addressed manually before a game can be considered portable.']}
    path=out/'compatibility-report.json'; path.write_text(json.dumps(report,indent=2,ensure_ascii=False)+'\n',encoding='utf-8')
    md=['# Web2PSP Compatibility Report','',f"Generated: {report['generated_utc']}",'',f"**Result:** {report['summary']['overall']}",'',f"Files: {len(files)} · Size: {total} bytes · Findings: {len(findings)}",'','## Entry points']+[f'- `{x}`' for x in report['summary']['html_entrypoints']]
    md+=['','## Findings']
    md += [f"- **{f['status'].upper()} — {f['feature']}** in `{f['file']}` ({f['occurrences']} occurrence(s)): {f['note']}" for f in findings] or ['No known patterns found. This is not a compatibility guarantee.']
    md+=['','## External references']+[f'- {x}' for x in externals]
    md+=['','## Important limitations']+[f'- {x}' for x in report['limitations']]
    (out/'compatibility-report.md').write_text('\n'.join(md)+'\n',encoding='utf-8')
    print(f"Analyzed {len(files)} files; {len(findings)} findings. Report: {out/'compatibility-report.md'}")
    return 0
if __name__=='__main__': sys.exit(main())
