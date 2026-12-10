#!/usr/bin/env python3
"""テンプレートの `#include "..."` を展開して 1 ファイルにする (提出用)。
出典: https://github.com/Misodango/kyopro/blob/main/ahc/templates/scripts/bundle.py

    python3 ahc/templates/scripts/bundle.py ahc/templates/samples/beam_goal.cpp -o main.cpp
    python3 ahc/templates/scripts/bundle.py --acc acc/cpp/main.cpp SOURCE -o main.cpp   # そのまま提出できる形

同じファイルは 1 回だけ展開し、`#pragma once` は消す。`#include <...>` と他の行はそのまま残す。
--acc を付けると、acc の main.cpp の `// clang-format on` の行までを先頭に付ける。
"""
import argparse
import os
import sys

MARK = '// clang-format on'


def acc_head(acc):
    with open(acc, encoding='utf-8') as f:
        lines = f.read().splitlines(keepends=True)
    for i, ln in enumerate(lines):
        if ln.startswith(MARK):
            return ''.join(lines[:i + 1])
    raise ValueError(f'{acc}: "{MARK}" の行がない')


def _resolve(name, here, include_dirs):
    for d in (here, *include_dirs):
        p = os.path.join(d, name)
        if os.path.isfile(p):
            return os.path.realpath(p)
    raise FileNotFoundError(f'#include "{name}" が見つからない (探した場所: {here}, {", ".join(map(str, include_dirs))})')


def bundle_text(source, include_dirs=(), acc=None):
    """source を展開した文字列を返す。循環 include は ValueError、見つからなければ FileNotFoundError。"""
    include_dirs = [str(d) for d in include_dirs]
    done = set()
    out = []

    def expand(path, chain):
        if path in chain:
            raise ValueError('include が循環している: ' + ' -> '.join(chain + [path]))
        if path in done:
            return
        done.add(path)
        with open(path, encoding='utf-8', newline='') as f:
            lines = f.read().splitlines(keepends=True)
        here = os.path.dirname(path)
        for ln in lines:
            s = ln.strip()
            if s == '#pragma once':
                continue
            if s.startswith('#include "') and s.count('"') >= 2:
                name = s.split('"')[1]
                expand(_resolve(name, here, include_dirs), chain + [path])
                continue
            out.append(ln)
        if out and not out[-1].endswith('\n'):
            out[-1] += '\n'

    expand(os.path.realpath(str(source)), [])
    body = ''.join(out)
    return (acc_head(str(acc)) if acc else '') + body


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('source')
    ap.add_argument('-o', '--output')
    ap.add_argument('--acc', help='先頭に付ける acc の main.cpp')
    ap.add_argument('-I', dest='include_dirs', action='append', default=[], metavar='DIR')
    a = ap.parse_args()
    try:
        text = bundle_text(a.source, a.include_dirs, a.acc)
    except (ValueError, OSError) as e:
        print(f'bundle.py: {e}', file=sys.stderr)
        return 1
    if a.output:
        with open(a.output, 'w', encoding='utf-8', newline='') as f:
            f.write(text)
    else:
        sys.stdout.buffer.write(text.encode('utf-8'))
    return 0


if __name__ == '__main__':
    sys.exit(main())
