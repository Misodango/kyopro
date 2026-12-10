"""run_all.py の -k の扱いと、mutate.py がそれをどう分類するかのテスト。

-k がテストを 1 本も選ばないときは (打ち間違いが緑にならないよう) 非 0 で終わる。
mutate.py は非 0 を killed と読むので、選択ゼロは error のままであることも確かめる。
"""
import subprocess
import sys
import unittest

import common
import mutate
import run_all


def listed(r):
    return [w for w in r.stdout.split() if w.startswith('test_')]


def run_all_py(*args):
    return subprocess.run([sys.executable, str(common.TESTS / 'run_all.py'), *args],
                          capture_output=True, text=True, timeout=120)


class RunAllSelection(unittest.TestCase):
    def test_k_matching_nothing_fails_with_message(self):
        r = run_all_py('-k', 'NoSuchTestAnywhere')
        self.assertEqual(r.returncode, run_all.NO_TESTS_STATUS, r.stdout + r.stderr)
        self.assertNotEqual(r.returncode, 1)  # テスト失敗 (1) と区別できる
        self.assertIn('-k に一致するテストがない', r.stderr)
        self.assertIn('NoSuchTestAnywhere', r.stderr)

    def test_list_with_no_match_also_fails(self):
        r = run_all_py('--list', '-k', 'NoSuchTestAnywhere')
        self.assertEqual(r.returncode, run_all.NO_TESTS_STATUS, r.stdout + r.stderr)

    def test_k_is_case_sensitive_substring(self):
        r = run_all_py('--list', '-k', 'CppUnits.test_sa')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(listed(r), ['test_cpp_units.CppUnits.test_sa'])
        self.assertEqual(run_all_py('--list', '-k', 'cppunits.test_sa').returncode, run_all.NO_TESTS_STATUS)
        # 部分一致なので test_sa は test_samples にも当たる
        self.assertGreater(len(listed(run_all_py('--list', '-k', 'test_sa'))), 1)

    def test_one_match_among_several_patterns_is_enough(self):
        r = run_all_py('--list', '-k', 'NoSuchTestAnywhere', '-k', 'CppUnits.test_sa')
        self.assertEqual(r.returncode, 0, r.stderr)


class MutateClassification(unittest.TestCase):
    def test_mutant_selecting_no_test_is_error_not_killed(self):
        m = next(x for x in mutate.MUTATIONS if x['name'] == 'accept_zero_gain')
        m = dict(m, name='tmp_select_nothing')
        r = mutate.run_one(m, ['NoSuchTestAnywhere'], timeout=120, keep=False)
        self.assertEqual(r['status'], 'error', r)
        self.assertIn('no test was selected', r['detail'])


if __name__ == '__main__':
    unittest.main()
