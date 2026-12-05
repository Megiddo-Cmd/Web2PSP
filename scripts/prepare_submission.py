#!/usr/bin/env python3
"""Safely inspect and extract an untrusted Web2PSP submission ZIP."""
from __future__ import annotations

import argparse
import os
import re
import shutil
import stat
import sys
import zipfile
from pathlib import Path, PurePosixPath

MAX_ARCHIVE_BYTES = 50 * 1024 * 1024
MAX_FILES = 5_000
MAX_EXPANDED_BYTES = 256 * 1024 * 1024
MAX_FILE_BYTES = 64 * 1024 * 1024
MAX_COMPRESSION_RATIO = 250
MAX_PATH_CHARS = 240
EXCLUDED_PROJECT_SEARCH = {'.git', 'output', '__pycache__'}
CHUNK_SIZE = 1024 * 1024


class SubmissionError(Exception):
    """Raised when an upload violates the intake limits."""


def safe_member_path(name: str) -> tuple[PurePosixPath, bool]:
    if not name or '\x00' in name or '\\' in name or len(name) > MAX_PATH_CHARS:
        raise SubmissionError('ZIP member path is invalid')
    if name.startswith('/') or re.match(r'^[A-Za-z]:', name):
        raise SubmissionError('ZIP member path is absolute')
    is_dir = name.endswith('/')
    path = PurePosixPath(name)
    if not path.parts or any(part in {'', '.', '..'} for part in path.parts):
        raise SubmissionError('ZIP member path contains traversal components')
    if any(len(part) > 120 for part in path.parts) or len(path.parts) > 16:
        raise SubmissionError('ZIP member path is too deep or long')
    return path, is_dir


def validate_file_type(info: zipfile.ZipInfo, is_dir: bool) -> None:
    if info.flag_bits & 0x1:
        raise SubmissionError('Encrypted ZIP entries are not supported')
    mode = (info.external_attr >> 16) & 0xFFFF
    kind = stat.S_IFMT(mode)
    if kind not in (0, stat.S_IFREG, stat.S_IFDIR):
        raise SubmissionError('Symlinks and special ZIP entries are not supported')
    if kind == stat.S_IFDIR and not is_dir:
        raise SubmissionError('ZIP entry type conflicts with its name')
    if kind == stat.S_IFREG and is_dir:
        raise SubmissionError('ZIP entry type conflicts with its name')
    if info.file_size < 0 or info.compress_size < 0:
        raise SubmissionError('ZIP entry size is invalid')


def extract_archive(archive: Path, destination: Path) -> Path:
    if not archive.is_file() or archive.stat().st_size < 22 or archive.stat().st_size > MAX_ARCHIVE_BYTES:
        raise SubmissionError('ZIP size is outside the allowed range')
    destination.mkdir(parents=True, exist_ok=False)
    resolved_dest = destination.resolve()
    seen: set[str] = set()
    files = 0
    declared_total = 0
    try:
        with zipfile.ZipFile(archive, 'r') as zf:
            infos = zf.infolist()
            if not infos or len(infos) > MAX_FILES + 500:
                raise SubmissionError('ZIP contains too many entries')
            for info in infos:
                relative, is_dir = safe_member_path(info.filename)
                validate_file_type(info, is_dir)
                normalized = relative.as_posix()
                collision_key = normalized.casefold()
                if collision_key in seen:
                    raise SubmissionError('ZIP contains duplicate or conflicting paths')
                seen.add(collision_key)
                if not is_dir:
                    files += 1
                    if files > MAX_FILES:
                        raise SubmissionError('ZIP contains too many files')
                    if info.file_size > MAX_FILE_BYTES:
                        raise SubmissionError('A ZIP file exceeds the per-file size limit')
                    declared_total += info.file_size
                    if declared_total > MAX_EXPANDED_BYTES:
                        raise SubmissionError('ZIP expands beyond the total size limit')
                    if info.file_size > 1024 * 1024 and (info.compress_size == 0 or info.file_size / info.compress_size > MAX_COMPRESSION_RATIO):
                        raise SubmissionError('ZIP compression ratio is too high')

            actual_total = 0
            for info in infos:
                relative, is_dir = safe_member_path(info.filename)
                target = (resolved_dest / Path(*relative.parts)).resolve()
                try:
                    target.relative_to(resolved_dest)
                except ValueError as exc:
                    raise SubmissionError('ZIP path escapes the extraction directory') from exc
                if is_dir:
                    target.mkdir(parents=True, exist_ok=True)
                    continue
                target.parent.mkdir(parents=True, exist_ok=True)
                if target.exists():
                    raise SubmissionError('ZIP contains conflicting file and directory paths')
                written = 0
                with zf.open(info, 'r') as source, target.open('xb') as output:
                    while True:
                        block = source.read(CHUNK_SIZE)
                        if not block:
                            break
                        written += len(block)
                        actual_total += len(block)
                        if written > MAX_FILE_BYTES or actual_total > MAX_EXPANDED_BYTES:
                            raise SubmissionError('ZIP expands beyond the extraction limit')
                        output.write(block)
                if written != info.file_size:
                    raise SubmissionError('ZIP entry size does not match its contents')
                os.chmod(target, 0o600)
    except SubmissionError:
        shutil.rmtree(destination, ignore_errors=True)
        raise
    except (OSError, zipfile.BadZipFile, RuntimeError, EOFError, NotImplementedError) as exc:
        shutil.rmtree(destination, ignore_errors=True)
        raise SubmissionError('ZIP archive could not be safely read') from exc

    candidates: list[Path] = []
    for item in resolved_dest.rglob('index.html'):
        rel_parts = item.relative_to(resolved_dest).parts
        if any(part in EXCLUDED_PROJECT_SEARCH for part in rel_parts):
            continue
        if item.is_file():
            candidates.append(item)
    if len(candidates) != 1:
        shutil.rmtree(destination, ignore_errors=True)
        raise SubmissionError('ZIP must contain exactly one project index.html at its root or one top-level folder')
    index = candidates[0]
    project = index.parent
    if project != resolved_dest and project.parent != resolved_dest:
        shutil.rmtree(destination, ignore_errors=True)
        raise SubmissionError('Project index.html must be at the ZIP root or one level below it')
    if not (project / 'index.html').is_file():
        shutil.rmtree(destination, ignore_errors=True)
        raise SubmissionError('Project root must contain index.html')
    return project


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive', required=True, type=Path)
    parser.add_argument('--destination', required=True, type=Path)
    args = parser.parse_args(argv)
    try:
        project = extract_archive(args.archive, args.destination)
        print(project)
        return 0
    except SubmissionError as exc:
        print(f'ERROR: {exc}', file=sys.stderr)
        return 2


if __name__ == '__main__':
    raise SystemExit(main(sys.argv[1:]))
