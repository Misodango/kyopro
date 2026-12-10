"""templates/scripts/bundle.py のテスト。"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import common


def write(root, rel, text):
    p = Path(root) / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(text, encoding='utf-8')
    return p


class BundleTest(unittest.TestCase):
    def setUp(self):
        self.mod = common._bundle_module()
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def test_nested_and_dedupe(self):
        write(self.root, 'a.hpp', '#pragma once\n// 出典 a\nint a;\n')
        write(self.root, 'sub/b.hpp', '#pragma once\n#include "../a.hpp"\n#include <vector>\nint b;\n')
        src = write(self.root, 'main.cpp', '#include "a.hpp"\n#include "sub/b.hpp"\n#include <map>\nint m;\n')
        out = self.mod.bundle_text(src)
        self.assertEqual(out.count('int a;'), 1)
        self.assertEqual(out.count('// 出典 a'), 1)
        self.assertNotIn('#pragma once', out)
        self.assertNotIn('#include "', out)
        self.assertIn('#include <vector>\n', out)
        self.assertIn('#include <map>\n', out)
        self.assertLess(out.index('int a;'), out.index('int b;'))
        self.assertLess(out.index('int b;'), out.index('int m;'))

    def test_pragma_once_removed_in_source(self):
        src = write(self.root, 'm.cpp', '#pragma once\nint x;\n')
        self.assertEqual(self.mod.bundle_text(src), 'int x;\n')

    def test_cycle(self):
        write(self.root, 'a.hpp', '#include "b.hpp"\n')
        write(self.root, 'b.hpp', '#include "a.hpp"\n')
        src = write(self.root, 'm.cpp', '#include "a.hpp"\n')
        with self.assertRaises(ValueError) as cm:
            self.mod.bundle_text(src)
        self.assertIn('a.hpp', str(cm.exception))
        self.assertIn('b.hpp', str(cm.exception))
        r = subprocess.run([sys.executable, str(common.templates_dir() / 'scripts' / 'bundle.py'), str(src)],
                           capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn('b.hpp', r.stderr)

    def test_include_dir_order(self):
        write(self.root, 'one/x.hpp', 'int one;\n')
        write(self.root, 'two/x.hpp', 'int two;\n')
        src = write(self.root, 'src/m.cpp', '#include "x.hpp"\n')
        out = self.mod.bundle_text(src, [self.root / 'one', self.root / 'two'])
        self.assertEqual(out, 'int one;\n')
        out = self.mod.bundle_text(src, [self.root / 'two', self.root / 'one'])
        self.assertEqual(out, 'int two;\n')
        # including file's directory comes first
        write(self.root, 'src/x.hpp', 'int local;\n')
        self.assertEqual(self.mod.bundle_text(src, [self.root / 'one']), 'int local;\n')

    def test_missing_include(self):
        src = write(self.root, 'm.cpp', '#include "nope.hpp"\n')
        with self.assertRaises(FileNotFoundError):
            self.mod.bundle_text(src)

    def test_acc_prefix(self):
        acc = write(self.root, 'acc.cpp', 'head1\n// clang-format off\n// clang-format on\ntail should go\n')
        src = write(self.root, 'm.cpp', 'int x;\n')
        out = self.mod.bundle_text(src, acc=acc)
        self.assertEqual(out, 'head1\n// clang-format off\n// clang-format on\nint x;\n')

    def test_acc_missing_marker(self):
        acc = write(self.root, 'acc.cpp', 'no marker\n')
        src = write(self.root, 'm.cpp', 'int x;\n')
        with self.assertRaises(ValueError):
            self.mod.bundle_text(src, acc=acc)
        r = subprocess.run([sys.executable, str(common.templates_dir() / 'scripts' / 'bundle.py'),
                            '--acc', str(acc), str(src)], capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)

    def test_cli_output_file(self):
        src = write(self.root, 'm.cpp', '#pragma once\nint x;\n')
        out = self.root / 'o.cpp'
        r = subprocess.run([sys.executable, str(common.templates_dir() / 'scripts' / 'bundle.py'),
                            str(src), '-o', str(out)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(out.read_text(encoding='utf-8'), 'int x;\n')

    def test_acc_head_matches_common(self):
        src = write(self.root, 'm.cpp', 'int x;\n')
        out = common.bundle(src)
        self.assertEqual(out, common.acc_head() + 'int x;\n')
        self.assertTrue(out.split('\n')[-3].startswith('// clang-format on') or '// clang-format on' in out)

    def test_samples(self):
        tdir = common.templates_dir()
        samples = sorted((tdir / 'samples').glob('*.cpp'))
        for s in samples:
            with self.subTest(sample=s.name):
                out = common.bundle(s)
                self.assertNotIn('#include "', out)
                self.assertNotIn('#pragma once', out)
                self.assertIn('// clang-format on', out)
                for ln in s.read_text(encoding='utf-8').splitlines():
                    if ln.startswith('#include "'):
                        inc = (s.parent / ln.split('"')[1]).resolve()
                        for l2 in inc.read_text(encoding='utf-8').splitlines():
                            if l2.startswith('// 出典'):
                                self.assertIn(l2, out.splitlines())


if __name__ == '__main__':
    unittest.main()
