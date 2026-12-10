"""run_all.py の -k の扱いと、mutate.py がそれをどう分類するかのテスト。

-k がテストを 1 本も選ばないときは (打ち間違いが緑にならないよう) 非 0 で終わる。
mutate.py は非 0 を killed と読むので、選択ゼロは error のままであることも確かめる。
"""
import os
import signal
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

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


class CompileCacheKey(unittest.TestCase):
    """ビルドキャッシュの鍵が、templates の外のヘッダ (include/ と AtCoder Library) の内容も見ること。"""
    SRC = '#include <dbg.hpp>\n#include <atcoder/all>\nint main() {}\n'

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        root = Path(self.tmp.name)
        self.inc = root / 'include'
        self.acl = root / 'acl'
        (self.acl / 'atcoder').mkdir(parents=True)
        self.inc.mkdir()
        (self.inc / 'dbg.hpp').write_text('#pragma once\n')
        (self.acl / 'atcoder' / 'all').write_text('#pragma once\n')  # 拡張子なしのファイル
        for patcher in (mock.patch.object(common, 'INCLUDE_DIR', self.inc),
                        mock.patch.object(common, 'ac_library_dir', lambda: self.acl)):
            patcher.start()
            self.addCleanup(patcher.stop)
        common._all_files_hash.cache_clear()
        self.addCleanup(common._all_files_hash.cache_clear)

    def compile(self):
        return common.compile_cpp(self.SRC, 'cachekey_probe', syntax_only=True,
                                  include_dirs=[self.inc, self.acl])

    def edit_then_expect_failure(self, path):
        self.compile()  # 成功して stamp が残る
        self.compile()
        path.write_text(path.read_text() + '#error broken\n')
        common._all_files_hash.cache_clear()  # 同じプロセスの中で書き換えたので、プロセス内キャッシュを捨てる
        with self.assertRaises(common.CompileError):
            self.compile()

    def test_editing_include_dir_header_invalidates_cache(self):
        self.edit_then_expect_failure(self.inc / 'dbg.hpp')

    def test_editing_acl_header_invalidates_cache(self):
        self.edit_then_expect_failure(self.acl / 'atcoder' / 'all')


class MutateClassification(unittest.TestCase):
    def test_mutant_selecting_no_test_is_error_not_killed(self):
        m = next(x for x in mutate.MUTATIONS if x['name'] == 'accept_zero_gain')
        m = dict(m, name='tmp_select_nothing')
        r = mutate.run_one(m, ['NoSuchTestAnywhere'], timeout=120, keep=False)
        self.assertEqual(r['status'], 'error', r)
        self.assertIn('no test was selected', r['detail'])

    # beam.cpp に #error を足したコンパイルできない変異。test_compile_fail は構文チェックだけなので速い
    BROKEN = dict(name='tmp_does_not_compile', file='beam.cpp',
                  old='chunk = std::max({rem * 2, rem + 32, chunk * 2});',
                  new='chunk = std::max({rem * 2, rem + 32, chunk * 2});\n#error mutant is broken\n',
                  tests=['test_compile_fail.CompileFail.test_search_without_rank'], why='テスト用: コンパイルできない')

    def test_mutant_that_does_not_compile_is_error_unless_expected(self):
        r = mutate.run_one(self.BROKEN, self.BROKEN['tests'], timeout=300, keep=False)
        self.assertEqual(r['status'], 'error', r)
        self.assertIn('does not compile', r['detail'])
        r = mutate.run_one(dict(self.BROKEN, expect_compile_error=True), self.BROKEN['tests'], timeout=300, keep=False)
        self.assertEqual(r['status'], 'killed', r)
        self.assertTrue(r['compile_error'], r)

    def test_build_failure_detection_on_output_shapes(self):
        cmd = 'compile failed: g++ -std=c++20 -O2 -Werror x.cpp\nx.cpp:1:1: error: boom\n'
        # CompileError がそのまま、self.fail(str(err)) 経由、setUpClass の再送出
        for head in ('common.CompileError: ', 'AssertionError: ', 'CompileError: '):
            self.assertTrue(mutate.has_build_failure('Traceback (most recent call last):\n  File "x"\n' + head + cmd), head)
        # 通常の失敗・test_compile_fail が正常に受けた失敗の診断は、ビルド失敗とみなさない
        self.assertFalse(mutate.has_build_failure('FAIL: test_x\nAssertionError: CompileError not raised\n'))
        self.assertFalse(mutate.has_build_failure("AssertionError: 'search' not found in ' error text '\n"))
        self.assertFalse(mutate.has_build_failure(''))
        self.assertFalse(mutate.has_build_failure(None))

    def test_compile_fail_tests_output_is_not_a_build_failure(self):
        r = run_all_py('--quick', '-k', 'test_compile_fail.CompileFail.test_try_widths_wrong_rank')
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertFalse(mutate.has_build_failure(r.stdout + r.stderr))

    def test_intended_compile_error_mutants_are_flagged(self):
        flagged = {m['name'] for m in mutate.MUTATIONS if m.get('expect_compile_error')}
        self.assertTrue({'reg_try_widths_deduction', 'reg_guard_sa', 'reg_guard_beam'} <= flagged, flagged)
        self.assertNotIn('grid_fallback', flagged)

    def test_equivalent_mutant_with_vanished_old_text_is_stale(self):
        m = next(x for x in mutate.MUTATIONS if x.get('equivalent'))
        self.assertEqual(mutate.run_one(m, m['tests'], 1, False)['status'], 'equivalent')
        r = mutate.run_one(dict(m, old=m['old'] + ' (no longer in the template)'), m['tests'], 1, False)
        self.assertEqual(r['status'], 'stale', r)
        self.assertIn('found 0 times', r['detail'])

    def test_children_do_not_inherit_ahc_update_golden(self):
        class Stop(Exception):
            pass
        seen = {}

        def fake_popen(cmd, **kw):
            seen['env'] = kw.get('env')
            raise Stop
        m = dict(next(x for x in mutate.MUTATIONS if x['name'] == 'accept_zero_gain'), name='tmp_env_probe')
        with mock.patch.dict(os.environ, {'AHC_UPDATE_GOLDEN': '1', 'AHC_TEST_KEEP_ME': 'x'}), \
                mock.patch.object(mutate.subprocess, 'Popen', fake_popen):
            try:
                with self.assertRaises(Stop):
                    mutate.run_one(m, m['tests'], 1, False)
            finally:
                shutil.rmtree(mutate.MUTANTS / 'tmp_env_probe', ignore_errors=True)
        self.assertIsNotNone(seen.get('env'), 'Popen に env が渡されていない (親の環境を丸ごと継承する)')
        self.assertNotIn('AHC_UPDATE_GOLDEN', seen['env'])
        self.assertEqual(seen['env'].get('AHC_TEST_KEEP_ME'), 'x')  # 他の変数は残す


def proc_table():
    """(pid, ppid, state, cmdline) の一覧。/proc が無い環境では None。"""
    if not os.path.isdir('/proc/self'):
        return None
    rows = []
    for d in os.listdir('/proc'):
        if not d.isdigit():
            continue
        try:
            with open(f'/proc/{d}/stat') as f:
                stat = f.read()
            with open(f'/proc/{d}/cmdline', 'rb') as f:
                cmd = f.read().replace(b'\0', b' ').decode(errors='replace')
        except OSError:
            continue
        rest = stat[stat.rindex(')') + 2:].split()
        rows.append((int(d), int(rest[1]), rest[0], cmd))
    return rows


def descendants(root_pid, rows):
    kids = {}
    for pid, ppid, _, _ in rows:
        kids.setdefault(ppid, []).append(pid)
    out, todo = set(), [root_pid]
    while todo:
        for c in kids.get(todo.pop(), []):
            if c not in out:
                out.add(c)
                todo.append(c)
    return out


class MutateInterrupt(unittest.TestCase):
    """mutate.py は run_all.py を別セッションで起動するので、端末の Ctrl-C は子に届かない。
    SIGINT で子 (とその子孫) を殺し、「中断」を出して 130 で終わること。"""
    NAME = 'tmp_sigint_hang'
    # sa.cpp の accept が gain >= 0 で無限ループする変異。test_sa のバイナリが走り続ける
    DRIVER = (
        'import sys; sys.path.insert(0, %r); import mutate\n'
        'mutate.MUTATIONS[:] = [dict(name=%r, file="sa.cpp", old="if (gain >= 0) return true;",\n'
        '    new="if (gain >= 0) { volatile int spin = 0; for (;;) spin = spin + 1; }",\n'
        '    tests=mutate.SA, why="hang")]\n'
        'sys.argv = ["mutate.py", "-j", "1", "--timeout", "300"]\n'
        'sys.exit(mutate.cli())\n')

    def start(self, sig=signal.SIGINT, ignore_sigint=False):
        code = self.DRIVER % (str(common.TESTS), self.NAME)
        pre = (lambda: signal.signal(signal.SIGINT, signal.SIG_IGN)) if ignore_sigint else None
        p = subprocess.Popen([sys.executable, '-c', code], stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                             text=True, start_new_session=True, preexec_fn=pre)
        self.addCleanup(self.cleanup, p)
        return p

    def cleanup(self, p):
        try:
            os.killpg(p.pid, signal.SIGKILL)  # 失敗したときに残さない
        except OSError:
            pass
        p.communicate()
        shutil.rmtree(mutate.MUTANTS / self.NAME, ignore_errors=True)

    def wait_for_work(self, p, timeout=120):
        """run_all.py の子が走り、さらにその下 (コンパイラかテストのバイナリ) が動くまで待つ。(run_all の pid, 子孫の pid 集合)"""
        end = time.time() + timeout
        while time.time() < end:
            if p.poll() is not None:  # (assert の msg 引数で communicate() すると生きている間ずっと待ってしまう)
                self.fail('mutate.py が早く終わった: ' + str(p.communicate()))
            rows = proc_table()
            run_all_pids = [pid for pid, _, _, cmd in rows if f'mutants/{self.NAME}' in cmd and 'run_all.py' in cmd]
            if run_all_pids:
                below = descendants(run_all_pids[0], rows)
                if below:
                    return run_all_pids[0], descendants(p.pid, rows)
            time.sleep(0.05)
        self.fail('run_all.py の子が動き出さない')

    def interrupt_and_check(self, sig, status, ignore_sigint=False):
        if proc_table() is None:
            self.skipTest('/proc が必要')
        p = self.start(ignore_sigint=ignore_sigint)
        _, family = self.wait_for_work(p)
        t0 = time.time()
        os.kill(p.pid, sig)
        try:
            out, err = p.communicate(timeout=10)
        except subprocess.TimeoutExpired:
            self.fail('SIGINT のあと 10 秒たっても mutate.py が終わらない')
        self.assertEqual(p.returncode, status, out + err)
        self.assertNotIn('Traceback', out + err)
        self.assertIn('中断', err)
        # 子と孫が全部いなくなっている (ゾンビは死んでいる扱い)
        deadline = time.time() + 5
        while True:
            alive = [(pid, cmd) for pid, _, st, cmd in proc_table() if pid in family and st != 'Z']
            leftover = [(pid, cmd[:120]) for pid, _, st, cmd in proc_table()
                        if f'mutants/{self.NAME}' in cmd and st != 'Z']
            if (not alive and not leftover) or time.time() > deadline:
                break
            time.sleep(0.1)
        self.assertEqual(alive, [], '子孫が残っている')
        self.assertEqual(leftover, [], '変異のディレクトリを参照するプロセスが残っている')
        self.assertLess(time.time() - t0, 10)

    def test_sigint_kills_in_flight_work_and_exits_130(self):
        self.interrupt_and_check(signal.SIGINT, 130)

    def test_sigterm_exits_143(self):
        self.interrupt_and_check(signal.SIGTERM, 143)

    def test_sigint_is_handled_even_when_inherited_as_ignored(self):
        self.interrupt_and_check(signal.SIGINT, 130, ignore_sigint=True)


if __name__ == '__main__':
    unittest.main()
