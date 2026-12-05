#!/usr/bin/env python3
"""Create a unique per-operation resource directory under output/."""
from datetime import datetime
from pathlib import Path
from typing import Optional, Union
import sys


def resource_name(project: str, now: Optional[datetime] = None) -> str:
    source = Path(project)
    name = source.name or source.resolve().name
    if source.suffix.lower() == ".zip":
        name = source.stem
    # Preserve the original folder name (including spaces and non-Latin characters).
    name = "".join(ch if ch.isprintable() and ch not in "/\\" else "_" for ch in name).strip() or "project"
    stamp = (now or datetime.now().astimezone()).strftime("%Y-%m-%d-%H-%M")
    return f"{stamp}-{name}"


def create_resource_dir(project: str, output_root: Union[str, Path], now: Optional[datetime] = None) -> Path:
    root = Path(output_root)
    root.mkdir(parents=True, exist_ok=True)
    base = resource_name(project, now)
    candidate = root / base
    suffix = 2
    while True:
        try:
            candidate.mkdir()
            return candidate
        except FileExistsError:
            candidate = root / f"{base}-{suffix:02d}"
            suffix += 1


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("Usage: resource_dir.py PROJECT_PATH OUTPUT_ROOT")
    print(create_resource_dir(sys.argv[1], sys.argv[2]))
