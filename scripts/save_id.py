#!/usr/bin/env python3
"""Generate a deterministic per-project PSP save identifier header."""
import argparse
import hashlib
import re
from pathlib import Path

def project_id(project: Path) -> str:
    project = project.resolve()
    explicit = project / '.web2psp-save-id'
    if explicit.exists():
        ident = explicit.read_text(encoding='ascii').strip()
        if not re.fullmatch(r'[A-Za-z0-9_-]{1,31}', ident):
            raise ValueError('invalid .web2psp-save-id; use 1-31 ASCII letters, digits, _ or -')
        return ident
    return 'p' + hashlib.sha256(str(project).encode('utf-8')).hexdigest()[:16]

def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument('project', type=Path)
    parser.add_argument('--header', type=Path, required=True)
    args = parser.parse_args()
    ident = project_id(args.project)
    args.header.parent.mkdir(parents=True, exist_ok=True)
    args.header.write_text('#ifndef WEB2PSP_PROJECT_DATA_H\n#define WEB2PSP_PROJECT_DATA_H\n#define WEB2PSP_SAVE_ID "' + ident + '"\n#endif\n', encoding='ascii')
    print('Project save ID: ' + ident)

if __name__ == '__main__':
    main()
