"""ahc/run.py と ahc/tune.py のテスト (標準ライブラリのみ)。

偽のコンテストディレクトリ (tools/in, a.out, vis, tester) を一時ディレクトリに作り、
import した関数の単体テストと、CLI を sys.executable で実行する end-to-end テストをする。
環境変数 AHC_TOOLS_DIR で run.py / tune.py の置き場所を差し替えられる (修正前との比較用)。
"""
from __future__ import annotations

import importlib.util
import json
import os
import shlex
import shutil
import signal
import stat
import sys
import tempfile
import time
import unittest
from pathlib import Path

import common

TOOLS_DIR = Path(os.environ.get('AHC_TOOLS_DIR') or common.AHC).resolve()
RUN_PY = TOOLS_DIR / 'run.py'
TUNE_PY = TOOLS_DIR / 'tune.py'
NSEEDS = 10


def _load(name, path):
    if str(path.parent) not in sys.path:
        sys.path.insert(0, str(path.parent))
    spec = importlib.util.spec_from_file_location(name, path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


run_mod = _load('ahc_run_under_test', RUN_PY)
tune_mod = _load('ahc_tune_under_test', TUNE_PY)

SHEBANG = f'#!{sys.executable}\n'

# 偽の解答。入力は seed 1 つ。P_X (既定 0) を読み "seed X" を出力する。
# P_MODE: errsleep (stderr に partial-debug を出して 30 秒寝る) / crash (exit 3) / empty (何も出さない) / sleep (30 秒寝る) / pidsleep (P_PIDFILE に pid を書いて 30 秒寝る)
# basepid: P_X が無い (= 基準の実行) ときだけ P_PIDDIR/<pid> を作って 30 秒寝る (試行は即終了)
# BASEFAIL=0,1: P_X が無い (= 基準の実行) ときだけそれらの seed で exit 3
A_OUT = SHEBANG + '''
import os, sys, time
seed = int(sys.stdin.read().split()[0])
mode = os.environ.get('P_MODE', '')
bf = os.environ.get('BASEFAIL', '')
if 'P_X' not in os.environ and bf and str(seed) in bf.split(','):
    sys.exit(3)
if mode == 'crash':
    sys.stderr.write('boom\\n')
    sys.exit(3)
if mode == 'sleep':
    time.sleep(30)
if mode == 'errsleep':
    sys.stderr.write('partial-debug\\n')
    sys.stderr.flush()
    time.sleep(30)
if mode == 'pidsleep':
    with open(os.environ['P_PIDFILE'], 'w') as f:
        f.write(str(os.getpid()))
    time.sleep(30)
if (mode == 'pidsleep2' or (mode == 'trialpid' and 'P_X' in os.environ)
        or (mode == 'basepid' and 'P_X' not in os.environ)):
    # P_PIDDIR/<pid> を作って 30 秒寝る (起動した a.out を全部数えるため)
    open(os.path.join(os.environ['P_PIDDIR'], str(os.getpid())), 'w').close()
    time.sleep(30)
if mode == 'empty':
    sys.exit(0)
x = os.environ.get('P_X', '0')
print(seed, x)
sys.stderr.write('X=%s\\n' % x)
'''

# vis in out: out が空なら Score = 0、でなければ seed*10 + X。
# VISFMT=exp なら `Score = 1e+06`、neg なら X が大きいほど小さい値 (最小化問題用)
VIS = SHEBANG + '''
import os, sys
t = open(sys.argv[2]).read().split()
if not t:
    print('Score = 0')
    sys.exit(0)
seed, x = int(t[0]), float(t[1])
f = os.environ.get('VISFMT', '')
if f == 'exp':
    print('Score = 1e+06')
elif f == 'neg':
    print('Score = %r' % (1000 + seed * 10 - x))
else:
    print('Score = %r' % (seed * 10 + x))
'''

# tester cmd...: cmd を実行し、stdout を中継し、stderr に Score = N を出す (インタラクティブ採点の代用)
TESTER = SHEBANG + '''
import subprocess, sys
p = subprocess.run(sys.argv[1:], stdin=sys.stdin, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
sys.stdout.write(p.stdout)
t = p.stdout.split()
if p.returncode or not t:
    sys.stderr.write(p.stderr)
    sys.exit(p.returncode or 1)
sys.stderr.write(p.stderr + 'Score = %r\\n' % (int(t[0]) * 10 + float(t[1])))
'''


def _write_exec(path: Path, text: str):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)
    path.chmod(path.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)


def pid_alive(pid: int) -> bool:
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    except PermissionError:
        return True
    try:  # ゾンビ (親が回収していない) は死んだものとみなす
        with open(f'/proc/{pid}/stat') as f:
            return f.read().rsplit(')', 1)[1].split()[0] != 'Z'
    except OSError:
        return True


def spawn_session(script, *args, cwd):
    """script を新しいセッションで起動する (テストが端末の代わりにシグナルを送るため)。"""
    import subprocess
    return subprocess.Popen([sys.executable, str(script), *args], cwd=cwd, start_new_session=True,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)


def wait_pidfiles(piddir: Path, limit=10.0):
    end = time.time() + limit
    while time.time() < end:
        pids = [int(p.name) for p in piddir.iterdir()]
        if pids:
            return pids
        time.sleep(0.05)
    return []


def wait_dead(pid: int, limit=3.0) -> bool:
    end = time.time() + limit
    while time.time() < end:
        if not pid_alive(pid):
            return True
        time.sleep(0.05)
    return not pid_alive(pid)


class SignalMixin:
    """子プロセスに SIGINT / SIGTERM を送って後始末を確かめる共通部分。"""

    def check_signal(self, script, args, sig, *, expect_started_max=2, expect_status=None, mode=None):
        """sig を送り、5 秒以内の終了・子の後始末・Traceback なし・終了コード (expect_status) を確かめる。"""
        piddir = self.d / 'pids'
        shutil.rmtree(piddir, ignore_errors=True)  # 繰り返し呼ばれても空から始める
        piddir.mkdir()
        p = spawn_session(script, f'MODE={mode or self.mode}', f'PIDDIR={piddir}', *args, cwd=self.d)
        self.addCleanup(lambda: p.poll() is None and (os.killpg(p.pid, signal.SIGKILL), p.wait()))
        pids = wait_pidfiles(piddir)
        self.addCleanup(lambda: [pid_alive(x) and os.kill(x, signal.SIGKILL) for x in
                                 [int(q.name) for q in piddir.iterdir()]])
        self.assertTrue(pids, 'a.out did not start')
        time.sleep(0.3)
        t0 = time.time()
        for sg in (sig if isinstance(sig, (tuple, list)) else (sig,)):
            os.kill(p.pid, sg)  # 複数なら間を空けず連続で送る
        try:
            out, err = p.communicate(timeout=5)
        except Exception:
            self.fail('process did not exit within 5 s after signal')
        self.assertLess(time.time() - t0, 5)
        pids = [int(q.name) for q in piddir.iterdir()]
        for pid in pids:
            self.assertTrue(wait_dead(pid), f'a.out pid {pid} survived')
        self.assertLessEqual(len(pids), expect_started_max, 'pending cases were not cancelled')
        self.assertNotIn('Traceback', err)
        if expect_status is not None:
            if isinstance(expect_status, (tuple, list)):
                self.assertIn(p.returncode, expect_status, err)
            else:
                self.assertEqual(p.returncode, expect_status, err)
        return out, err


class ContestCase(unittest.TestCase):
    """偽のコンテストディレクトリ (self.d) を用意する基底クラス。"""

    interactive = False

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory(prefix='ahc_tools_')
        self.addCleanup(self._tmp.cleanup)
        self.d = Path(self._tmp.name)
        for s in range(NSEEDS):
            (self.d / 'tools' / 'in').mkdir(parents=True, exist_ok=True)
            (self.d / 'tools' / 'in' / f'{s:04d}.txt').write_text(f'{s}\n')
        rel = self.d / 'tools' / 'target' / 'release'
        _write_exec(rel / 'vis', VIS)
        if self.interactive:
            _write_exec(rel / 'tester', TESTER)
        _write_exec(self.d / 'a.out', A_OUT)

    def cli(self, script, *args, env=None, timeout=60):
        r = common.run([sys.executable, script, *args], env=env, timeout=timeout, cwd=self.d)
        return r

    def run_py(self, *args, **kw):
        return self.cli(RUN_PY, *args, **kw)

    def tune_py(self, *args, **kw):
        return self.cli(TUNE_PY, *args, **kw)

    def assert_clean_failure(self, r, *words):
        self.assertNotEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertNotIn('Traceback', r.stderr)
        self.assertTrue(r.stderr.strip(), 'no message')
        for w in words:
            self.assertIn(w, r.stderr)


class RunUnit(unittest.TestCase):
    def test_parse_seeds_forms(self):
        # 範囲・単独・カンマ区切り・空要素の読み飛ばし
        p = run_mod.parse_seeds
        self.assertEqual(p('0-3'), [0, 1, 2, 3])
        self.assertEqual(p('7'), [7])
        self.assertEqual(p('1,3,5-6'), [1, 3, 5, 6])
        self.assertEqual(p('1,,2'), [1, 2])
        self.assertEqual(p(''), [])

    def test_parse_seeds_dedupe_keeps_first(self):
        # 重複した seed は最初の 1 つだけ残す (P4)
        self.assertEqual(run_mod.parse_seeds('1,1,2'), [1, 2])
        self.assertEqual(run_mod.parse_seeds('3,0-4,2'), [3, 0, 1, 2, 4])

    def test_parse_seeds_errors(self):
        # 不正な指定は ValueError (traceback ではなく main が message にする) (P4)
        for bad in ('5-3', '0-3-5', 'x', '1,a', '-3', '1-'):
            with self.subTest(bad):
                with self.assertRaises(ValueError):
                    run_mod.parse_seeds(bad)

    def test_parse_params(self):
        # K=V は最初の = で分ける。= が無い・K が空は ValueError (P4)
        self.assertEqual(run_mod.parse_params(['A=1', 'B=x=y']), {'A': '1', 'B': 'x=y'})
        self.assertEqual(run_mod.parse_params(['E=']), {'E': ''})
        for bad in ('FOO', '=3'):
            with self.subTest(bad):
                with self.assertRaises(ValueError):
                    run_mod.parse_params([bad])

    def test_relative(self):
        # 最大化: 比の平均 / None は 0 点 / base が 0 か無い seed は飛ばす / 最小化は base/score
        rel = run_mod.relative
        self.assertAlmostEqual(rel({0: 110, 1: 90}, {0: 100, 1: 100}, False), 1.0)
        self.assertAlmostEqual(rel({0: 100, 1: None}, {0: 100, 1: 100}, False), 0.5)
        self.assertAlmostEqual(rel({0: 200, 1: 50}, {0: 100, 2: 100}, False), 2.0)
        self.assertAlmostEqual(rel({0: 200, 1: 50}, {0: 0, 1: 100}, False), 0.5)
        self.assertAlmostEqual(rel({0: 50, 1: 200}, {0: 100, 1: 100}, True), 1.25)
        self.assertEqual(rel({}, {}, False), 0.0)

    def test_score_re_exponent(self):
        # P1: 指数表記も 1 つの数として読む
        def last(text):
            m = run_mod.SCORE_RE.findall(text)
            return float(m[-1]) if m else None
        self.assertEqual(last('Score = 1e+06\n'), 1000000.0)
        self.assertEqual(last('Score = 1.5e9'), 1.5e9)
        self.assertEqual(last('Score = -3.25E-2'), -0.0325)
        self.assertEqual(last('Score = 2.E3'), 2000.0)
        self.assertEqual(last('Score = .5'), 0.5)

    def test_score_re_plain_forms(self):
        # 整数・小数・負数・CRLF・末尾空白・複数あれば最後・数でない最後は無視
        def last(text):
            m = run_mod.SCORE_RE.findall(text)
            return float(m[-1]) if m else None
        self.assertEqual(last('Score = 12345  \r\n'), 12345.0)
        self.assertEqual(last('Score=-42'), -42.0)
        self.assertEqual(last('Score = 12.75'), 12.75)
        self.assertEqual(last('Score = 5\nScore = 7\n'), 7.0)
        self.assertEqual(last('Score = 5\nScore = 1e+06\n'), 1000000.0)
        self.assertEqual(last('Score = 10\nScore = abc\n'), 10.0)
        self.assertIsNone(last('no score here'))


class TuneUnit(unittest.TestCase):
    def test_parse_space(self):
        sp, fx = tune_mod.parse_space(['T0=1:1000:log', 'W=-2:2', 'N=1:9:int', 'TL=500'])
        self.assertEqual(sp['T0'], (1.0, 1000.0, 'log'))
        self.assertEqual(sp['W'], (-2.0, 2.0, 'lin'))
        self.assertEqual(sp['N'], (1.0, 9.0, 'int'))
        self.assertEqual(fx, {'TL': '500'})

    def test_parse_space_errors(self):
        # P5: 不正な指定は ValueError
        cases = ['X', 'X=a:b', 'X=1:b', 'X=0:10:foo', 'X=0:10:log', 'X=-5:5:log', 'X=1:0:log',
                 'X=1:2:lin:4', 'X=nan:3', '=1:2']
        for bad in cases:
            with self.subTest(bad):
                with self.assertRaises(ValueError):
                    tune_mod.parse_space([bad, 'Y=1:2'])
        with self.assertRaises(ValueError):  # 探索する変数が 1 つも無い
            tune_mod.parse_space(['X=4', 'Y=5'])

    def test_from_unit_to_unit_inverse(self):
        # lin / log で互いに逆。int は丸め。u は [0, 1] に切る
        for kind, lo, hi in (('lin', -2.0, 2.0), ('lin', 10.0, 0.0), ('log', 0.01, 10.0)):
            for u in (0.0, 0.25, 0.5, 1.0):
                x = tune_mod.from_unit(u, lo, hi, kind)
                self.assertAlmostEqual(tune_mod.to_unit(x, lo, hi, kind), u, places=9)
        v = tune_mod.from_unit(0.5, 1.0, 10.0, 'int')
        self.assertIsInstance(v, int)
        self.assertEqual(v, 6)
        self.assertEqual(tune_mod.from_unit(-3.0, 1.0, 9.0, 'int'), 1)
        self.assertEqual(tune_mod.from_unit(7.0, 1.0, 9.0, 'int'), 9)
        self.assertAlmostEqual(tune_mod.from_unit(2.0, 0.5, 8.0, 'log'), 8.0)

    def test_fmt(self):
        self.assertEqual(tune_mod.fmt({'A': 1.5, 'N': 3, 'TL': '500'}), 'A=1.5 N=3 TL=500')


class RunCli(ContestCase):
    def test_basic_summary_and_files(self):
        # 全 seed 成功: 件数・mean・sum、out/NNNN.txt と .err、P_X が解答に届く
        r = self.run_py('-s', '0-4', 'X=2')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('cases 5  fail 0  mean 22.0  sum 110  max time', r.stdout)
        self.assertEqual((self.d / 'out' / '0003.txt').read_text().split(), ['3', '2'])
        self.assertIn('X=2', (self.d / 'out' / '0003.err').read_text())
        self.assertNotIn('0003', r.stdout)  # -v なしでは成功ケースを表示しない

    def test_verbose_lines_in_seed_order(self):
        r = self.run_py('-s', '3,1,2', '-v')
        rows = [ln.split()[0] for ln in r.stdout.splitlines() if ln[:4].isdigit()]
        self.assertEqual(rows, ['0003', '0001', '0002'])

    def test_save_and_base(self):
        # --save で runs/base.json、--base で seed ごとに比較、--min で win/lose が逆
        r = self.run_py('-s', '0-4', '--save', 'base')
        self.assertIn('saved runs/base.json', r.stdout)
        saved = json.loads((self.d / 'runs' / 'base.json').read_text())
        self.assertEqual(saved, {str(s): s * 10.0 for s in range(5)})
        r = self.run_py('-s', '0-4', '--base', 'base', 'X=3')
        self.assertIn('vs base: relative', r.stdout)
        self.assertIn('win 5  lose 0', r.stdout)
        r = self.run_py('-s', '0-4', '--base', 'base', 'X=3', '--min')
        self.assertIn('win 0  lose 5', r.stdout)

    def test_crash_mode_all_fail_but_summary(self):
        # a.out が異常終了: 全 seed FAIL、要約は出て終了コード 1
        r = self.run_py('-s', '0-2', 'MODE=crash')
        self.assertEqual(r.returncode, 1, r.stderr)  # 全滅は終了コード 1 (P7)
        self.assertEqual(r.stdout.count('FAIL'), 3)
        self.assertIn('cases 3  fail 3  mean 0.0  sum 0', r.stdout)
        self.assertIn('boom', (self.d / 'out' / '0001.err').read_text())

    def test_empty_output_scores_zero(self):
        # 出力なし: vis が Score = 0 を返すので失敗ではなく 0 点
        r = self.run_py('-s', '0-1', 'MODE=empty')
        self.assertIn('cases 2  fail 0  mean 0.0  sum 0', r.stdout)

    def test_missing_input_file(self):
        # 入力が無い seed は、何も実行する前に message つきで終了
        r = self.run_py('-s', '8-12')
        self.assertEqual(r.returncode, 1)
        self.assertIn('tools/in/0010.txt', r.stderr)
        self.assertNotIn('Traceback', r.stderr)
        self.assertFalse((self.d / 'out' / '0008.txt').exists())

    def test_p1_exponent_score_end_to_end(self):
        # P1: vis が `Score = 1e+06` を出しても 1000000 として扱う
        r = self.run_py('-s', '1', '-v', env={'VISFMT': 'exp'})
        self.assertIn('1000000', r.stdout)
        self.assertIn('mean 1000000.0  sum 1000000', r.stdout)

    def test_p4_duplicate_seeds(self):
        # P4: -s 1,1,2 は 2 ケース、fail 0
        r = self.run_py('-s', '1,1,2')
        self.assertIn('cases 2  fail 0', r.stdout)

    def test_p3_timeout_option(self):
        # P3: --timeout が効く (0.5 秒で打ち切られ FAIL、30 秒は待たない)
        t0 = time.time()
        r = self.run_py('-s', '0', '--timeout', '0.5', 'MODE=sleep', timeout=25)
        self.assertLess(time.time() - t0, 15)
        self.assertEqual(r.returncode, 1, r.stderr)  # 全滅は 1 (P7)
        self.assertIn('FAIL', r.stdout)
        self.assertIn('cases 1  fail 1', r.stdout)
        self.assertIn('max time 0.50s', r.stdout)
        # 十分長ければ普通に通る
        r = self.run_py('-s', '0', '--timeout', '20')
        self.assertIn('cases 1  fail 0', r.stdout)

    def test_p4_bad_inputs_fail_fast(self):
        # P4: 不正な入力は traceback なしの 1 行 message で、ケースを走らせる前 (out/ を作る前) に終了
        cases = [
            (['FOO'], 'K=V'),
            (['-s', '5-3'], 'seed'),
            (['-s', '0-3-5'], 'seed'),
            (['-s', 'x'], 'seed'),
            (['-s', ''], 'seed'),
            (['-j', '0'], '-j'),
            (['--base', 'nope'], 'nope'),
            (['-c', './nonexist'], 'nonexist'),
            (['-c', 'no_such_program_xyz'], 'no_such_program_xyz'),
            (['-c', './tools'], 'tools'),  # ディレクトリは実行できない
            (['--timeout', '0'], 'timeout'),
        ]
        for args, word in cases:
            with self.subTest(args=args):
                r = self.run_py('-s', '0-1', *args) if '-s' not in args else self.run_py(*args)
                self.assert_clean_failure(r, word)
                self.assertFalse((self.d / 'out').exists(), 'cases were run')
                self.assertFalse((self.d / 'runs').exists())

    def test_p4_not_executable_command(self):
        (self.d / 'plain.txt').write_text('x')
        (self.d / 'plain.txt').chmod(0o644)
        r = self.run_py('-s', '0', '-c', './plain.txt')
        self.assert_clean_failure(r, 'plain.txt')
        self.assertFalse((self.d / 'out').exists())

    def test_p4_missing_vis(self):
        # P4: plain モードで vis が無い
        (self.d / 'tools' / 'target' / 'release' / 'vis').unlink()
        r = self.run_py('-s', '0-1')
        self.assert_clean_failure(r, 'vis')
        self.assertFalse((self.d / 'out').exists())

    def test_p2_plain_timeout_kills_process_and_writes_err(self):
        # P2: タイムアウトで a.out が残らない。.err に timeout と書く (古い .err は上書き)
        pidfile = self.d / 'pid'
        (self.d / 'out').mkdir()
        (self.d / 'out' / '0000.err').write_text('STALE\n')
        r = self.run_py('-s', '0', '--timeout', '1.5', 'MODE=pidsleep', f'PIDFILE={pidfile}', timeout=25)
        self.assertEqual(r.returncode, 1, r.stderr)  # 全滅は 1 (P7)
        self.assertTrue(pidfile.exists(), 'a.out did not start')
        pid = int(pidfile.read_text())
        self.addCleanup(lambda: pid_alive(pid) and os.kill(pid, signal.SIGKILL))
        self.assertTrue(wait_dead(pid), f'pid {pid} is still alive')
        err = (self.d / 'out' / '0000.err').read_text()
        self.assertNotIn('STALE', err)
        self.assertIn('TIMEOUT', err)


    def test_p2_bad_save_base_names_rejected_before_run(self):
        # P2: --save / --base の名前は実行前に検査する (実行後に保存で失敗して結果を失わない)
        for args in (['--save', 'a/b'], ['--save', ''], ['--base', 'a/b'], ['--base', ''],
                     ['--save', os.sep + 'x']):
            with self.subTest(args=args):
                r = self.run_py('-s', '0-1', *args)
                self.assert_clean_failure(r, args[0])
                self.assertNotIn('cases', r.stdout)
                self.assertFalse((self.d / 'out').exists(), 'ran before validating')

    def test_p2_save_creates_runs_dir_up_front(self):
        r = self.run_py('-s', '0-1', '--save', 'ok')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertTrue((self.d / 'runs' / 'ok.json').exists())

    def test_p3_timeout_keeps_partial_stderr(self):
        # P3: タイムアウトまでに出た stderr も .err に残す (先頭は TIMEOUT 行)
        r = self.run_py('-s', '0', '--timeout', '1.5', 'MODE=errsleep', timeout=25)
        self.assertIn('fail 1', r.stdout)
        err = (self.d / 'out' / '0000.err').read_text()
        self.assertTrue(err.startswith('TIMEOUT after 1.5 s\n'), err)
        self.assertIn('partial-debug', err)

    def test_p5_infinite_or_huge_timeout_rejected(self):
        for v in ('inf', '-inf', 'nan', '1e9', '86401', '0'):
            with self.subTest(v=v):
                r = self.run_py('-s', '0', '--timeout', v)
                self.assert_clean_failure(r, '--timeout')
                self.assertFalse((self.d / 'out').exists())
        r = self.run_py('-s', '0', '--timeout', '86400')
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_p6_param_after_options(self):
        # P6: オプションの後ろの K=V も受ける。前に書いた形も同じ結果
        a = self.run_py('X=2', 'Y=1', '-s', '0-3', '-v')
        b = self.run_py('-s', '0-3', 'X=2', '-v', 'Y=1')
        c = self.run_py('-v', '-s', '0-3', 'X=2', 'Y=1', '--min')
        for r in (a, b, c):
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn('cases 4  fail 0  mean 17.0  sum 68', r.stdout)
        self.assertEqual([ln.split()[0] for ln in a.stdout.splitlines()[:4]],
                         [ln.split()[0] for ln in b.stdout.splitlines()[:4]])
        self.assertEqual((self.d / 'out' / '0001.txt').read_text().split(), ['1', '2'])
        r = self.run_py('-s', '0', 'bad')  # K=V でない引数は今までどおり clean に拒否
        self.assert_clean_failure(r, 'K=V')

    def test_p7_all_failed_exits_1_and_does_not_save(self):
        # P7: 全滅は stderr に message、保存しない、終了コード 1。一部失敗は今までどおり 0
        r = self.run_py('-s', '0-2', 'MODE=crash', '--save', 'allbad')
        self.assertEqual(r.returncode, 1)
        self.assertNotIn('Traceback', r.stderr)
        self.assertIn('失敗', r.stderr)
        self.assertNotIn('saved', r.stdout)
        self.assertFalse((self.d / 'runs' / 'allbad.json').exists())
        self.assertEqual(r.stdout.count('FAIL'), 3)
        r = self.run_py('-s', '0-3', 'MODE=none', env={'BASEFAIL': '1,2'})  # P_X なし = 1,2 だけ失敗
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('fail 2', r.stdout)


class RunSignalPlain(SignalMixin, ContestCase):
    mode = 'pidsleep2'
    ARGS = ('-s', '0-5', '-j', '2', '--timeout', '20')

    def test_sigint_kills_children_and_exits(self):
        _, err = self.check_signal(RUN_PY, self.ARGS, signal.SIGINT, expect_status=130)
        self.assertIn('中断', err)

    def test_sigterm_kills_children_and_exits(self):
        _, err = self.check_signal(RUN_PY, self.ARGS, signal.SIGTERM, expect_status=143)
        self.assertIn('中断', err)

    def test_p4_two_signals_back_to_back(self):
        # P4: (SIGINT と SIGTERM が同時なら Python は番号順に処理するので、終了コードは 130 か 143)
        # 2 発目が数 ms 以内に来ても後始末が中断されない (トレースバックなし、子は残らない、終了コード固定)
        cases = [((signal.SIGINT, signal.SIGINT), 130)] * 2 + [
            ((signal.SIGTERM, signal.SIGINT), (130, 143)),
            ((signal.SIGINT, signal.SIGTERM), (130, 143)),
            ((signal.SIGTERM, signal.SIGTERM), 143)]
        for i, (sigs, status) in enumerate(cases):
            with self.subTest(i=i, sigs=[int(x) for x in sigs]):
                _, err = self.check_signal(RUN_PY, self.ARGS, sigs, expect_status=status)
                self.assertIn('中断', err)


class RunInteractive(ContestCase):
    interactive = True

    def test_scores_from_tester_stderr(self):
        # tester があれば `tester ./a.out < in > out`、スコアは tester の stderr の Score =
        r = self.run_py('-s', '0-3', 'X=1')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('cases 4  fail 0  mean 16.0  sum 64', r.stdout)
        self.assertEqual((self.d / 'out' / '0002.txt').read_text().split(), ['2', '1'])

    def test_failure_in_tester(self):
        r = self.run_py('-s', '0-1', 'MODE=crash')
        self.assertIn('cases 2  fail 2', r.stdout)

    def test_p2_interactive_timeout_kills_grandchild(self):
        # P2: tester の子 (a.out) もタイムアウトで殺す (以前は孤児になって走り続けた)
        pidfile = self.d / 'pid'
        r = self.run_py('-s', '0', '--timeout', '1.5', 'MODE=pidsleep', f'PIDFILE={pidfile}', timeout=25)
        self.assertEqual(r.returncode, 1, r.stderr)  # 全滅は 1 (P7)
        self.assertTrue(pidfile.exists(), 'a.out did not start')
        pid = int(pidfile.read_text())
        self.addCleanup(lambda: pid_alive(pid) and os.kill(pid, signal.SIGKILL))
        self.assertTrue(wait_dead(pid), f'pid {pid} is still alive')
        self.assertIn('TIMEOUT', (self.d / 'out' / '0000.err').read_text())
        self.assertIn('cases 1  fail 1', r.stdout)


class RunSignalInteractive(RunSignalPlain):
    interactive = True


class TuneCli(SignalMixin, ContestCase):
    mode = 'trialpid'

    def test_sigint_during_trials_reports_and_cleans_up(self):
        # base は即終了 (P_X なし)、試行は a.out が 30 秒寝る。SIGINT で 中断 と最良の表示、子も残らない
        out, err = self.check_signal(TUNE_PY, ('X=0:10', '-s', '0-5', '-j', '2', '-n', '5', '--timeout', '20'),
                                     signal.SIGINT, expect_status=130)
        self.assertIn('中断', out)
        self.assertIn('既定値より良いものは見つからなかった', out)
        self.assertNotIn('Traceback', err)

    def test_sigterm_during_trials_reports_and_exits_143(self):
        # P1: SIGTERM でも最良を表示して 143 (wrapper が中断を判別できる)
        out, err = self.check_signal(TUNE_PY, ('X=0:10', '-s', '0-5', '-j', '2', '-n', '5', '--timeout', '20'),
                                     signal.SIGTERM, expect_status=143)
        self.assertIn('中断', out)
        self.assertIn('既定値より良いものは見つからなかった', out)

    def test_p4_two_signals_during_trials(self):
        # P4: 試行中に連続シグナル: 最良の表示は出て、終了コードは最初のシグナル、子も残らない
        args = ('X=0:10', '-s', '0-5', '-j', '2', '-n', '5', '--timeout', '20')
        for i, (sigs, status) in enumerate([((signal.SIGINT, signal.SIGINT), 130),
                                            ((signal.SIGTERM, signal.SIGINT), (130, 143))]):
            with self.subTest(i=i, sigs=[int(x) for x in sigs]):
                out, _ = self.check_signal(TUNE_PY, args, sigs, expect_status=status)
                self.assertIn('中断', out)
                self.assertIn('既定値より良いものは見つからなかった', out)

    def test_p6_param_after_options(self):
        r = self.tune_py('X=0:10', '-s', '0-1', '-n', '2', 'Y=3', '--min', 'Z=4')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('Y=3', r.stdout)
        self.assertIn('Z=4', r.stdout)
        r = self.tune_py('X=0:10', '-s', '0-1', '-n', '1', '-q')  # 不明なオプションは今までどおり拒否
        self.assert_clean_failure(r, 'unrecognized')

    def test_p8_followup_forwards_jobs_and_quotes_params(self):
        r = self.tune_py('X=0:10', 'Y=a b', 'Z=$HOME', '-s', '0-2', '-n', '3', '-j', '3',
                         env={'HOME': str(self.d)})
        self.assertEqual(r.returncode, 0, r.stderr)
        cmds = [ln for ln in r.stdout.splitlines() if ' -s 100-199' in ln]
        self.assertEqual(len(cmds), 2, r.stdout)
        run_py = shlex.quote(str(RUN_PY))
        for c in cmds:
            self.assertIn('python3 %s -s 100-199 -j 3 ' % run_py, c)  # ~/kyopro ではないので絶対パス
            self.assertIn("'Y=a b'", c)
            self.assertIn("'Z=$HOME'", c)
            self.assertEqual(shlex.split(c)[1], str(RUN_PY))
        self.assertIn('X=', cmds[1])
        # 既定の -j 6 は付けない
        r = self.tune_py('X=0:10', '-s', '0-1', '-n', '2')
        self.assertNotIn(' -j ', [ln for ln in r.stdout.splitlines() if ' -s 100-199' in ln][0])

    def test_p8_followup_uses_tilde_form_when_script_lives_in_home(self):
        home = self.d / 'home'
        (home / 'kyopro').mkdir(parents=True)
        (home / 'kyopro' / 'ahc').symlink_to(TOOLS_DIR)
        r = self.cli(home / 'kyopro' / 'ahc' / 'tune.py', 'X=0:10', '-s', '0-1', '-n', '2',
                     env={'HOME': str(home)})
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('python3 ~/kyopro/ahc/run.py -s 100-199 --save def', r.stdout)

    def test_sigint_during_base_run_exits_cleanly(self):
        # 基準の実行 (P_X なし) の最中に SIGINT: トレースバックなし、中断、130、a.out は残らない
        _, err = self.check_signal(TUNE_PY, ('X=0:10', '-s', '0-5', '-j', '2', '-n', '5', '--timeout', '20'),
                                   signal.SIGINT, expect_status=130, mode='basepid')
        self.assertIn('中断', err)

    def test_end_to_end(self):
        # X=0:10 を 5 試行: 完走、tune.tsv に 5 行、スコアは X に比例して増えるので書き戻しが出る
        r = self.tune_py('X=0:10', '-s', '0-2', '-n', '5', '-j', '3')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(len((self.d / 'runs' / 'tune.tsv').read_text().splitlines()), 5)
        self.assertEqual(r.stdout.count('rel '), 5 + 1)  # 試行 5 + "best rel"
        self.assertIn('param("X",', r.stdout)
        self.assertIn('run.py -s 100-199 -j 3 --save def', r.stdout)
        self.assertIn('run.py -s 100-199 -j 3 --base def X=', r.stdout)

    def test_p3_timeout_option_accepted(self):
        r = self.tune_py('X=0:10', '-s', '0-1', '-n', '1', '--timeout', '5')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('[  1/1]', r.stdout)

    def test_p3_timeout_makes_base_fail(self):
        # --timeout が評価まで届く: 0.5 秒では寝る解答の基準が全滅して終了する
        r = self.tune_py('X=0:10', 'MODE=sleep', '-s', '0', '-n', '1', '--timeout', '0.5', timeout=25)
        self.assertNotEqual(r.returncode, 0)
        self.assertNotIn('Traceback', r.stderr)
        self.assertNotIn('[  1/1]', r.stdout)

    def test_p5_bad_specs_fail_before_base_run(self):
        # P5: 不正な指定は traceback なしで、基準の実行 (out/ の作成) より前に終了
        cases = [
            (['X'], 'X'),
            (['X=a:b'], 'number'),
            (['X=0:10:foo'], 'kind'),
            (['X=0:10:log'], 'log'),
            (['X=-5:5:log'], 'log'),
            (['X=4'], '変数'),
            (['X=4', 'Y=5'], '変数'),
            (['X=0:10', '-s', '5-3'], 'seed'),
            (['X=0:10', '-s', '0-3-5'], 'seed'),
            (['X=0:10', '-s', 'x'], 'seed'),
            (['X=0:10', '-j', '0'], '-j'),
            (['X=0:10', '-c', './nonexist'], 'nonexist'),
        ]
        for args, word in cases:
            with self.subTest(args=args):
                r = self.tune_py(*args)
                self.assert_clean_failure(r, word)
                self.assertNotIn('base (code defaults)', r.stdout)
                self.assertFalse((self.d / 'out').exists(), 'base run happened')
                self.assertFalse((self.d / 'runs').exists())

    def test_p5_missing_vis(self):
        (self.d / 'tools' / 'target' / 'release' / 'vis').unlink()
        r = self.tune_py('X=0:10', '-s', '0-1')
        self.assert_clean_failure(r, 'vis')
        self.assertFalse((self.d / 'out').exists())

    def test_p6_base_fails_everywhere(self):
        # P6: 基準が全 seed で失敗 → 失敗 seed を表示して message つきで終了 (試行は始めない)
        r = self.tune_py('X=0:10', '-s', '0-2', '-n', '3', env={'BASEFAIL': '0,1,2'})
        self.assert_clean_failure(r, 'base')
        self.assertIn('0 1 2', r.stderr)
        self.assertNotIn('[  1/3]', r.stdout)
        self.assertEqual((self.d / 'runs' / 'tune.tsv').read_text(), '')  # 試行は 1 つも走っていない

    def test_p6_base_fails_on_some_seeds(self):
        # P6: 一部だけ失敗 → どの seed か表示して続行
        r = self.tune_py('X=0:10', '-s', '0-3', '-n', '2', env={'BASEFAIL': '1,3'})
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('warn: base で失敗した seed があります: 1 3', r.stderr)
        self.assertIn('[  2/2]', r.stdout)

    def test_p7_followup_commands_default(self):
        # P7: 既定値のときは余計なフラグを付けない。固定パラメータは付く
        r = self.tune_py('X=0:10', 'TL=500', '-s', '0-2', '-n', '3')
        self.assertEqual(r.returncode, 0, r.stderr)
        cmds = [ln for ln in r.stdout.splitlines() if 'run.py -s 100-199' in ln]
        self.assertEqual(len(cmds), 2, r.stdout)
        save, base = cmds
        for c in cmds:
            self.assertNotIn('--min', c)
            self.assertNotIn(' -c ', c)
            self.assertNotIn('--timeout', c)
            self.assertIn('TL=500', c)
        self.assertIn('--save def', save)
        self.assertNotIn('X=', save)
        self.assertIn('--base def', base)
        self.assertIn('X=', base)

    def test_p7_followup_commands_with_options(self):
        # P7: --min, -c CMD, --timeout, 固定パラメータが --save / --base の両方に入る
        _write_exec(self.d / 'solver', A_OUT)
        r = self.tune_py('X=0:10', 'Y=7', 'TL=500', '--min', '-c', './solver', '--timeout', '7',
                         '-s', '0-2', '-n', '3', env={'VISFMT': 'neg'})
        self.assertEqual(r.returncode, 0, r.stderr)
        cmds = [ln for ln in r.stdout.splitlines() if 'run.py -s 100-199' in ln]
        self.assertEqual(len(cmds), 2, r.stdout)
        for c in cmds:
            for w in ('--min', '-c ./solver', '--timeout 7', 'Y=7', 'TL=500'):
                self.assertIn(w, c)
        self.assertIn('--save def', cmds[0])
        self.assertIn('--base def', cmds[1])
        self.assertIn('X=', cmds[1])

    def test_p7_command_with_spaces_is_quoted(self):
        # P7: 空白を含む -c は shell でそのまま貼れるよう quote する
        _write_exec(self.d / 'solver', A_OUT)
        r = self.tune_py('X=0:10', '-c', './solver  --flag', '-s', '0-1', '-n', '2')
        # 引数付きの解答コマンドは偽の a.out では解釈されないが、実行はできる
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("-c './solver  --flag'", r.stdout)


if __name__ == '__main__':
    unittest.main()
