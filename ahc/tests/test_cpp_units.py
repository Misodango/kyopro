"""ahc/tests/cpp/test_*.cpp を (sanitize, g++) / (release, g++) / (release, clang++) でビルドして実行する。

cpp/test_xxx.cpp ごとに test_xxx メソッドを import 時に生成する (run_all.py -k xxx でその 1 本だけが
ビルド・実行される)。ビルドはメソッド内で行い、setUpClass では何もしない。
"""
import unittest

import common


def _matrix():
    m = [('sanitize', 'g++'), ('release', 'g++')]
    if 'clang++' in common.compilers():
        m.append(('release', 'clang++'))
    return m


def _make_test(src):
    def test(self):
        jobs = [dict(source=src, name=src.stem, mode=mode, cxx=cxx,
                     include_dirs=[common.templates_dir(), common.TESTS / 'cpp'])
                for mode, cxx in _matrix()]
        for (mode, cxx), res in zip(_matrix(), common.compile_many(jobs)):
            with self.subTest(source=src.name, mode=mode, cxx=cxx):
                if isinstance(res, Exception):
                    self.fail(str(res))
                r = common.run([res], timeout=300)
                if r.returncode != 0:
                    out = (r.stdout + r.stderr).splitlines()[-80:]
                    self.fail(f'exit status {r.returncode}\n' + '\n'.join(out))
    test.__name__ = f'test_{src.stem[len("test_"):]}'
    test.__doc__ = f'build and run cpp/{src.name}'
    return test


class CppUnits(unittest.TestCase):
    def test_sources_exist(self):
        self.assertTrue(_SOURCES, 'no cpp/test_*.cpp found')


_SOURCES = sorted((common.TESTS / 'cpp').glob('test_*.cpp'))
for _src in _SOURCES:
    _t = _make_test(_src)
    setattr(CppUnits, _t.__name__, _t)


if __name__ == '__main__':
    unittest.main()
