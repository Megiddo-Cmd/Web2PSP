#!/usr/bin/env python3
"""Create a deterministic stored ZIP of project files and an assembly .incbin wrapper."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import zipfile

EXCLUDED_DIRS = {'.git', 'node_modules', '__pycache__', '.venv', 'venv', 'output'}
MANIFEST = '__web2psp__/manifest.json'
INPUT_MAPPER = '__web2psp__/input-mapper.js'
DEFAULT_INPUT_MAPPER = Path(__file__).resolve().parents[1] / 'examples/hello-web/libs/Web2PSP.js'


def project_files(root: Path, include_server: bool = True) -> list[Path]:
    result = []
    for path in root.rglob('*'):
        rel = path.relative_to(root)
        if any(part in EXCLUDED_DIRS for part in rel.parts):
            continue
        if not include_server and rel.parts and rel.parts[0] == 'server':
            continue
        if path.is_symlink() or not path.is_file():
            continue
        name = PurePosixPath(*rel.parts).as_posix()
        if name.startswith('__web2psp__/'):
            raise ValueError(f'__web2psp__/ is a reserved bundle namespace')
        result.append(path)
    return sorted(result, key=lambda p: p.relative_to(root).as_posix())


def create_bundle(project: Path, archive: Path, assembly: Path,
                  include_server: bool = True,
                  input_mapper: Path = DEFAULT_INPUT_MAPPER) -> tuple[int, int]:
    root = project.resolve(strict=True)
    if not root.is_dir():
        raise ValueError('project must be a directory')
    paths = project_files(root, include_server=include_server)
    records = []
    payloads = []
    for path in paths:
        rel = path.relative_to(root).as_posix()
        data = path.read_bytes()
        records.append({'path': rel, 'size': len(data), 'sha256': hashlib.sha256(data).hexdigest()})
        payloads.append((rel, data))
    helper = input_mapper.read_bytes()
    records.append({'path': INPUT_MAPPER, 'size': len(helper), 'sha256': hashlib.sha256(helper).hexdigest(), 'runtime': True})
    payloads.append((INPUT_MAPPER, helper))
    manifest = (json.dumps({'format': 'web2psp-project-bundle-v1', 'files': records}, ensure_ascii=False, indent=2) + '\n').encode('utf-8')
    archive.parent.mkdir(parents=True, exist_ok=True)
    # ZIP_STORED enables direct zero-copy access from the PSP runtime without zlib.
    with zipfile.ZipFile(archive, 'w', compression=zipfile.ZIP_STORED) as zf:
        for name, data in payloads:
            info = zipfile.ZipInfo(name, date_time=(2020, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_STORED
            info.external_attr = 0o100644 << 16
            zf.writestr(info, data, compress_type=zipfile.ZIP_STORED)
        info = zipfile.ZipInfo(MANIFEST, date_time=(2020, 1, 1, 0, 0, 0))
        info.compress_type = zipfile.ZIP_STORED
        info.external_attr = 0o100644 << 16
        zf.writestr(info, manifest, compress_type=zipfile.ZIP_STORED)
    # Keep the assembly independent of the host path; make runs with the build directory as cwd.
    assembly.write_text(
        '.section .rodata\n'
        '.balign 16\n'
        '.global web2psp_project_bundle_start\n'
        '.global web2psp_project_bundle_end\n'
        'web2psp_project_bundle_start:\n'
        '.incbin "project.bundle.zip"\n'
        'web2psp_project_bundle_end:\n'
        '.section .note.GNU-stack,"",@progbits\n',
        encoding='ascii',
    )
    return len(paths), archive.stat().st_size


def main() -> int:
    ap = argparse.ArgumentParser(description='Bundle a web project folder for embedding in a PSP EBOOT.')
    ap.add_argument('project', type=Path)
    ap.add_argument('--archive', required=True, type=Path)
    ap.add_argument('--assembly', required=True, type=Path)
    ap.add_argument('--include-server', choices=('yes', 'no'), default='yes')
    ap.add_argument('--input-mapper', type=Path, default=DEFAULT_INPUT_MAPPER)
    args = ap.parse_args()
    try:
        count, size = create_bundle(args.project, args.archive, args.assembly,
                                    include_server=args.include_server == 'yes',
                                    input_mapper=args.input_mapper)
    except (OSError, ValueError, zipfile.BadZipFile) as exc:
        ap.error(str(exc))
    print(f'Bundled {count} project files into {args.archive} ({size} bytes, ZIP_STORED); assets are embedded in EBOOT.')
    if size > 8 * 1024 * 1024:
        print('WARNING: embedded project bundle exceeds 8 MiB and increases PSP executable memory use.', flush=True)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
