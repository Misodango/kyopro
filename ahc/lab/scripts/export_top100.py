#!/usr/bin/env python3
"""Export one improved solver as a self-contained C++17 submission.

Example:
  python3 scripts/export_top100.py ahc051 --out submission.cpp

Local quoted includes are expanded recursively. Standard-library includes remain
unchanged. No default destination is used, so existing frozen submissions are
never overwritten implicitly.
"""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
SOURCE_URL = 'https://github.com/Misodango/kyopro/tree/main/ahc/lab'
SUPPORTED = ('ahc028', 'ahc042', 'ahc051')
LOCAL_INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"\n]+)"\s*(?://[^\n]*)?$')
PRAGMA_ONCE = re.compile(r'^\s*#\s*pragma\s+once\s*(?://[^\n]*)?$')


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def expand(source: Path, seen: set[Path], inputs: dict[str, str]) -> str:
    source = source.resolve()
    if not source.is_relative_to(ROOT):
        raise ValueError(f'Local include is outside the project: {source}')
    relative = source.relative_to(ROOT).as_posix()
    if source in seen:
        return f'// Already included: {relative}\n'
    if not source.is_file():
        raise FileNotFoundError(f'Missing local include: {relative}')
    seen.add(source)
    raw = source.read_bytes()
    inputs[relative] = sha256(raw)
    parts = [f'// BEGIN {relative} (SHA-256 {inputs[relative]})\n']
    for line in raw.decode('utf-8').splitlines():
        match = LOCAL_INCLUDE.match(line)
        if match:
            parts.append(expand(source.parent / match.group(1), seen, inputs))
        elif not PRAGMA_ONCE.match(line):
            parts.append(line + '\n')
    parts.append(f'// END {relative}\n')
    return ''.join(parts)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('problem', choices=SUPPORTED)
    parser.add_argument('--out', type=Path, required=True,
                        help='Explicit destination for the standalone C++ source')
    args = parser.parse_args()
    source = ROOT / 'specialized' / f'{args.problem}.cpp'
    inputs: dict[str, str] = {}
    body = expand(source, set(), inputs)
    destination = args.out.resolve()
    if any(destination == ROOT / name for name in inputs):
        parser.error('--out must not overwrite a source file or included header')
    header = (
        f'// Standalone {args.problem} solver, exported from:\n'
        f'// {SOURCE_URL}\n'
        f'// Rebuild: python3 scripts/export_top100.py {args.problem} --out submission.cpp\n'
        '// Local includes expanded; C++17 standard-library includes retained.\n\n'
    )
    rendered = (header + body).encode('utf-8')
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(rendered)
    print(json.dumps({'problem': args.problem, 'output': str(destination),
                      'sha256': sha256(rendered), 'bytes': len(rendered),
                      'source_url': SOURCE_URL, 'inputs': inputs}, ensure_ascii=False))


if __name__ == '__main__':
    main()
