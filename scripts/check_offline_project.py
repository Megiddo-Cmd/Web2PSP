#!/usr/bin/env python3
"""Reject project features that cannot be built under Web2PSP offline mode."""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path

EXCLUDED_DIRS = {'.git', 'node_modules', 'output', '.venv', 'venv', '__pycache__'}
SOURCE_SUFFIXES = {'.html', '.htm', '.js', '.mjs', '.cjs', '.jsx', '.ts', '.tsx'}
WEBSOCKET_RE = re.compile(
    r'\bWebSocket\b|\bwss?://|\b(?:socket\.io|sockjs|websocket)\b', re.IGNORECASE
)
REMOTE_SCRIPT_RE = re.compile(
    r'<script\b[^>]*\bsrc\s*=\s*["\']\s*(?:https?:)?//', re.IGNORECASE
)
WEBSOCKET_PACKAGES = {
    'ws', 'websocket', 'socket.io', 'socket.io-client', 'sockjs-client',
    'engine.io', 'engine.io-client', 'reconnecting-websocket', 'isomorphic-ws',
    'uwebsockets.js',
}
DEPENDENCY_GROUPS = ('dependencies', 'devDependencies', 'optionalDependencies', 'peerDependencies')


def _inside_excluded(relative: Path) -> bool:
    return any(part in EXCLUDED_DIRS for part in relative.parts)


def _has_websocket_dependency(package_json: Path) -> bool:
    try:
        manifest = json.loads(package_json.read_text(encoding='utf-8'))
    except (OSError, UnicodeError, json.JSONDecodeError):
        return False
    if not isinstance(manifest, dict):
        return False
    for group in DEPENDENCY_GROUPS:
        dependencies = manifest.get(group, {})
        if isinstance(dependencies, dict) and WEBSOCKET_PACKAGES.intersection(dependencies):
            return True
    return False


def validate_project(project: Path) -> list[str]:
    """Return reasons the project cannot be built in offline mode."""
    root = project.resolve()
    if not root.is_dir():
        return [f'Project directory does not exist: {root}']

    errors: list[str] = []
    if (root / 'server').is_dir():
        errors.append('Project contains server/; offline builds only support client-side projects.')

    for path in sorted(root.rglob('*')):
        relative = path.relative_to(root)
        if _inside_excluded(relative) or path.is_symlink() or not path.is_file():
            continue
        if path.name == 'package.json' and _has_websocket_dependency(path):
            errors.append(f'WebSocket dependency declared in {relative.as_posix()}.')
        if path.suffix.lower() not in SOURCE_SUFFIXES:
            continue
        try:
            text = path.read_text(encoding='utf-8')
        except (OSError, UnicodeError):
            continue
        if path.suffix.lower() in {'.html', '.htm'} and REMOTE_SCRIPT_RE.search(text):
            errors.append(f'Remote/CDN script reference found in {relative.as_posix()}.')
        if WEBSOCKET_RE.search(text):
            errors.append(f'WebSocket reference found in {relative.as_posix()}.')

    return errors


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print('Usage: check_offline_project.py PROJECT_DIR', file=sys.stderr)
        return 2
    errors = validate_project(Path(argv[1]))
    if errors:
        print('ERROR: --offline cannot build this project:', file=sys.stderr)
        for error in errors:
            print(f'  - {error}', file=sys.stderr)
        print('Remove unsupported server/WebSocket/remote-script requirements. Without --offline, server/ may only be packaged as inert data; it still does not run or enable network APIs.', file=sys.stderr)
        return 2
    print('[Web2PSP offline] Project passed server, WebSocket, and remote-script checks.')
    return 0


if __name__ == '__main__':
    raise SystemExit(main(sys.argv))
