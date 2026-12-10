#!/usr/bin/env python3
"""AHC テンプレートのテストを全部実行する。どのディレクトリからでも動く。

    python3 ahc/tests/run_all.py [--quick] [--timing] [-k PATTERN] [-v] [--cxx g++,clang++]
                                 [--templates DIR] [--clean] [--list]
"""
import argparse
import os
import shutil
import subprocess
import sys
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
NO_TESTS_STATUS = 2  # -k が 1 本も選ばなかったときの終了コード (テスト失敗の 1 と区別する。mutate.py も参照)


def iter_tests(suite):
    for t in suite:
        if isinstance(t, unittest.TestSuite):
            yield from iter_tests(t)
        else:
            yield t


def first_line(cmd):
    try:
        r = subprocess.run([cmd, '--version'], capture_output=True, text=True)
        return (r.stdout or r.stderr).splitlines()[0]
    except (OSError, IndexError):
        return 'unavailable'


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--quick', action='store_true', help='軽量版 (g++ のみ・反復少なめ)')
    ap.add_argument('--timing', action='store_true', help='時間計測系のテストも走らせる')
    ap.add_argument('-k', action='append', default=[], metavar='PATTERN', help='テスト id に含まれる文字列 (大文字小文字を区別する部分一致、複数で OR)')
    ap.add_argument('-v', action='store_true')
    ap.add_argument('--cxx', help='コンパイラ (カンマ区切り)')
    ap.add_argument('--templates', help='テンプレートのディレクトリ (AHC_TEMPLATES_DIR)')
    ap.add_argument('--clean', action='store_true', help='build ディレクトリを消してから始める')
    ap.add_argument('--list', action='store_true', help='テスト id を列挙して終わる')
    a = ap.parse_args()

    if a.quick:
        os.environ['AHC_TEST_QUICK'] = '1'
    if a.timing:
        os.environ['AHC_TEST_TIMING'] = '1'
    if a.cxx:
        os.environ['AHC_TEST_CXX'] = a.cxx
    if a.templates:
        os.environ['AHC_TEMPLATES_DIR'] = str(Path(a.templates).resolve())
    sys.path.insert(0, str(HERE))
    import common

    if a.clean:
        shutil.rmtree(common.BUILD, ignore_errors=True)

    print('python', sys.version.split()[0])
    for cxx in common.compilers():
        print(f'{cxx}: {first_line(cxx)}')
    if common.ac_library_is_stub():
        print('ac-library: stub (AtCoder Library not found; set AC_LIBRARY)')
    else:
        print(f'ac-library: {common.ac_library_dir()}')
    print(f'templates: {common.templates_dir()}')
    print(f'quick={common.quick()} timing={common.timing()}', flush=True)

    suite = unittest.TestLoader().discover(str(HERE), pattern='test_*.py', top_level_dir=str(HERE))
    if a.k:
        filtered = unittest.TestSuite(t for t in iter_tests(suite) if any(p in t.id() for p in a.k))
        if not any(True for _ in iter_tests(filtered)):
            # 打ち間違いで「何も走らずに成功」にしない。mutate.py は終了コード NO_TESTS_STATUS を「選択ゼロ (error)」と読む
            print(f'-k に一致するテストがない: {" ".join(a.k)}  (--list でテスト id を確認する)', file=sys.stderr)
            return NO_TESTS_STATUS
        suite = filtered
    if a.list:
        for t in iter_tests(suite):
            print(t.id())
        return 0
    t0 = time.time()
    res = unittest.TextTestRunner(verbosity=2 if a.v else 1).run(suite)
    print(f'total wall time: {time.time() - t0:.1f} s')
    return 0 if res.wasSuccessful() else 1


if __name__ == '__main__':
    sys.exit(main())
