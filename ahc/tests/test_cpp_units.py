"""ahc/tests/cpp/test_*.cpp を (sanitize, g++) / (release, g++) / (release, clang++) でビルドして実行する。"""
import unittest

import common


def _matrix():
    m = [('sanitize', 'g++'), ('release', 'g++')]
    if 'clang++' in common.compilers():
        m.append(('release', 'clang++'))
    return m


class CppUnits(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.sources = sorted((common.TESTS / 'cpp').glob('test_*.cpp'))
        cls.keys, jobs = [], []
        for src in cls.sources:
            for mode, cxx in _matrix():
                cls.keys.append((src, mode, cxx))
                jobs.append(dict(source=src, name=src.stem, mode=mode, cxx=cxx,
                                 include_dirs=[common.templates_dir(), common.TESTS / 'cpp']))
        cls.results = dict(zip(cls.keys, common.compile_many(jobs)))

    def test_cpp_units(self):
        self.assertTrue(self.sources, 'no cpp/test_*.cpp found')
        for (src, mode, cxx), res in self.results.items():
            with self.subTest(source=src.name, mode=mode, cxx=cxx):
                if isinstance(res, Exception):
                    self.fail(str(res))
                r = common.run([res], timeout=300)
                if r.returncode != 0:
                    out = (r.stdout + r.stderr).splitlines()[-80:]
                    self.fail(f'exit status {r.returncode}\n' + '\n'.join(out))


if __name__ == '__main__':
    unittest.main()
