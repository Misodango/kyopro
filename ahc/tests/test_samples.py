"""ahc/templates/samples/ の例題を実際にビルドして走らせる end-to-end テスト。

出典: https://github.com/Misodango/kyopro/blob/main/ahc/tests/test_samples.py

出力の正しさは validators.py (C++ と独立な Python) で確かめる。性質は
  1 入力例 / 2 anytime (P_TL 0,1,5) / 3 端の入力 / 4 壊れた入力 (終了コード 1) / 5 ランダム小入力 /
  6 決定性 / 7 P_CHECK=1 / 8 P_STATS=1 (標準出力は変わらない) / 9 パラメータの両端 / 10 時間 (--timing) /
  G golden (承認テスト。AHC_UPDATE_GOLDEN=1 で書き直す)。
ビルドは release (g++) と、--quick でなければ sanitize (g++)。実行は並列 (CPU 数)。
"""
import concurrent.futures
import difflib
import os
import random
import time
import unittest

import common
import validators as V

SAMPLES_DIR = common.templates_dir() / 'samples'
GOLDEN = common.TESTS / 'golden'

# kind: 問題の種類。det: 時計に依存しない設定 (出力が毎回同じになる)。check: P_CHECK=1 に対応するか。
# width: P_WIDTH を読むか。nostats: P_STATS を読まない (beam_grid だけ)。
SAMPLES = {
    'sa_tour':         dict(kind='tour', det=dict(P_STEPS=20000, P_TL=100000), check=True),
    'sa_tour_forward': dict(kind='tour', det=dict(P_STEPS=20000, P_TL=100000), check=True),
    'beam_grid':       dict(kind='grid', det=dict(P_TL=100000), width=True, nostats=True),
    'chokudai_grid':   dict(kind='grid', det=dict(P_TL=100000)),
    'sa_sequence':     dict(kind='goal', det=dict(P_STEPS=20000, P_TL=100000), check=True),
    'beam_goal':       dict(kind='goal', det=dict(P_TL=100000), width=True),
    'beam_then_climb': dict(kind='goal', det=dict(P_STEPS=20000, P_TL=100000, P_BEAM_TL=100000),
                            check=True, width=True),
}
SANITIZER_WORDS = ('Sanitizer', 'runtime error', 'ERROR: ')

_BIN = {}


def modes():
    return ['release'] if common.quick() else ['release', 'sanitize']


def setUpModule():
    keys = [(n, m) for n in SAMPLES for m in modes()]
    res = common.compile_many([dict(source=SAMPLES_DIR / f'{n}.cpp', name=f'samples_{n}', mode=m)
                               for n, m in keys])
    _BIN.update(zip(keys, res))


def binary(name, mode):
    b = _BIN.get((name, mode))
    if isinstance(b, Exception):
        raise AssertionError(f'build of {name} ({mode}) failed:\n{b}')
    assert b is not None, f'{name} ({mode}) was not built'
    return b


def sample_input(kind):
    return (SAMPLES_DIR / 'inputs' / f'{kind}.txt').read_text()


def execute(case, timeout=240):
    """case = (name, mode, input, env) を実行して (CompletedProcess, 経過秒) を返す。"""
    name, mode, inp, env = case
    t0 = time.perf_counter()
    r = common.run([binary(name, mode)], input=inp, env=env, timeout=timeout)
    return r, time.perf_counter() - t0


def execute_all(cases, timeout=240):
    with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count() or 2) as ex:
        return list(ex.map(lambda c: execute(c, timeout), cases))


def tail(s, n=600):
    return s if len(s) <= n else '...' + s[-n:]


class SampleBase(unittest.TestCase):
    def verify(self, kind, inp, r, label):
        """終了コード 0・出力が正しい・予備解より悪くない、を確かめる。"""
        self.assertEqual(r.returncode, 0, f'{label}: exit {r.returncode}\nstderr: {tail(r.stderr)}')
        try:
            value, baseline = V.judge(kind, inp, r.stdout)
        except AssertionError as e:
            self.fail(f'{label}: invalid output: {e}\nstdout: {tail(r.stdout)}\ninput: {tail(inp, 300)}')
        self.assertFalse(V.worse(kind, value, baseline),
                         f'{label}: worse than the fallback ({value} vs {baseline})\ninput: {tail(inp, 300)}')
        return value

    def run_cases(self, cases):
        """cases = [(label, name, mode, input, env)] を並列に実行し、正しさを確かめる。"""
        results = execute_all([c[1:] for c in cases])
        for (label, name, mode, inp, env), (r, _) in zip(cases, results):
            with self.subTest(case=f'{name} {mode} {label}'):
                self.verify(SAMPLES[name]['kind'], inp, r, f'{name} {mode} {label} env={env}')

    def run_reject(self, cases):
        # 壊れた入力を受け入れた実装は無限ループになり得るので、正常なら一瞬で終わる分だけ待つ。
        results = execute_all([c[1:] for c in cases], timeout=30)
        for (label, name, mode, inp, env), (r, _) in zip(cases, results):
            with self.subTest(case=f'{name} {mode} {label}'):
                self.assertEqual(r.returncode, 1,
                                 f'{name} {mode} {label}: expected exit status exactly 1, got {r.returncode}\n'
                                 f'stderr: {tail(r.stderr)}')
                for word in SANITIZER_WORDS:
                    self.assertNotIn(word, r.stderr, f'{name} {mode} {label}: sanitizer report')


def each(names=None, kind=None, flag=None):
    for n, s in SAMPLES.items():
        if names and n not in names:
            continue
        if kind and s['kind'] != kind:
            continue
        if flag and not s.get(flag):
            continue
        yield n, s


def every_mode(**kw):
    for n, s in each(**kw):
        for m in modes():
            yield n, s, m


# ---------------------------------------------------------------- 入力の集まり
def edge_inputs(kind):
    """端の入力 (性質 3)。(label, text) のリスト。"""
    out = []
    rng = random.Random(3)
    if kind == 'tour':
        for n in range(1, 6):
            out.append((f'n={n}', V.gen_tour(rng, n)))
            out.append((f'n={n} all-same', V.fmt_tour([(7, 7)] * n)))
            out.append((f'n={n} duplicates', V.gen_tour(rng, n, span=1)))
        out.append(('n=8 duplicates', V.gen_tour(rng, 8, span=2)))
        out.append(('n=6 collinear', V.fmt_tour([(i * 3, 0) for i in (0, 4, 1, 5, 2, 3)])))
    elif kind == 'grid':
        for h, w in [(1, 2), (2, 1), (1, 7), (7, 1), (3, 3)]:
            for t in (0, 1, 2, 10):
                out.append((f'{h}x{w} T={t}', V.gen_grid(rng, h, w, t, negative=(t == 2))))
        out.append(('2x2 T=50', V.gen_grid(rng, 2, 2, 50)))
        out.append(('1x400 T=3', V.gen_grid(rng, 1, 400, 3)))
        out.append(('400x1 T=3', V.gen_grid(rng, 400, 1, 3)))
        out.append(('20x20 T=60', V.gen_grid(rng, 20, 20, 60)))
        out.append(('3x3 negative T=10', V.gen_grid(rng, 3, 3, 10, negative=True)))
    else:
        out.append(('1x1 K=0', V.fmt_goal(1, 1, [])))
        out.append(('5x5 K=0', V.fmt_goal(5, 5, [])))
        out.append(('5x5 K=1', V.fmt_goal(5, 5, [(3, 4)])))
        out.append(('1x2 K=1', V.fmt_goal(1, 2, [(0, 1)])))
        out.append(('target right of start', V.fmt_goal(4, 4, [(0, 1)])))
        out.append(('target below start', V.fmt_goal(4, 4, [(1, 0)])))
        out.append(('both neighbours', V.fmt_goal(4, 4, [(1, 0), (0, 1)])))
        out.append(('far corner', V.fmt_goal(12, 12, [(11, 11)])))
        cells = [(r, c) for r in range(9) for c in range(9) if (r, c) != (0, 0)]
        out.append(('9x9 K=64 random', V.fmt_goal(9, 9, rng.sample(cells, 64))))
        out.append(('9x9 K=64 skipping 16', V.fmt_goal(9, 9, [x for x in cells if x not in set(cells[::5])][:64])))
        out.append(('1x30 K=5', V.gen_goal(rng, 1, 30, 5)))
        out.append(('30x1 K=5', V.gen_goal(rng, 30, 1, 5)))
        out.append(('1x30 K=29 (all cells)', V.fmt_goal(1, 30, [(0, c) for c in range(1, 30)])))
        out.append(('30x1 K=29 (all cells)', V.fmt_goal(30, 1, [(r, 0) for r in range(1, 30)])))
        out.append(('1x65 K=64 (all cells)', V.fmt_goal(1, 65, [(0, c) for c in range(1, 65)])))
        out.append(('1000x1000 K=2', V.fmt_goal(1000, 1000, [(999, 999), (500, 3)])))
    return out


def malformed_inputs(kind):
    """壊れた入力 (性質 4)。どれも終了コード 1 になる。"""
    if kind == 'tour':
        return [('empty', ''), ('only spaces', '  \n'), ('N=0', '0\n'), ('N=-1', '-1\n'),
                ('not a number', 'abc\n'),
                ('missing coordinates', '3\n1 2\n3 4\n'), ('missing last y', '3\n1 2\n3 4\n5'),
                ('N only', '5\n'), ('non-numeric point', '2\n1 2\nx y\n')]
    if kind == 'grid':
        return [('empty', ''), ('H*W=1', '1 1 0\n5\n'), ('H*W=1 T=3', '1 1 3\n5\n'),
                ('H*W=401', '401 1 2\n' + '1\n' * 401), ('1x401', '1 401 2\n' + '1 ' * 401 + '\n'),
                ('21x20', '21 20 2\n' + '1 ' * 420 + '\n'),
                ('negative T', '2 2 -1\n1 2\n3 4\n'), ('H=0', '0 5 1\n'), ('W=0', '5 0 1\n'),
                ('H=-1', '-1 5 1\n1 1 1 1 1\n'), ('truncated points', '2 2 1\n1 2\n3\n'),
                ('no points', '2 2 1\n'), ('header only', '3 3\n'), ('non-numeric point', '1 2 1\n1 x\n')]
    ok = [(1, 1), (2, 3)]
    return [('empty', ''), ('K=65', V.fmt_goal(9, 9, [(i // 9 + 1, i % 9) for i in range(65)])),
            ('K=65 header only', '9 9 65\n'), ('K=-1', '3 3 -1\n'), ('H=0', '0 3 0\n'), ('W=0', '3 0 0\n'),
            ('H*W>1e6', '1001 1000 0\n'),
            ('target at (0,0)', V.fmt_goal(3, 3, [(1, 1), (0, 0)])),
            ('target at (0,0) first', V.fmt_goal(3, 3, [(0, 0)])),
            ('duplicate targets', V.fmt_goal(3, 3, ok + [(1, 1)])),
            ('duplicate targets (inside the board)', V.fmt_goal(3, 3, [(1, 1), (2, 2), (1, 1)])),
            ('duplicate targets (adjacent)', V.fmt_goal(3, 3, [(2, 1), (2, 1)])),
            ('row == H', V.fmt_goal(3, 3, [(3, 2)])), ('column == W', V.fmt_goal(3, 3, [(2, 3)])),
            ('row outside', V.fmt_goal(3, 3, [(3, 0)])), ('column outside', V.fmt_goal(3, 3, [(0, 3)])),
            ('negative row', V.fmt_goal(3, 3, [(-1, 1)])), ('negative column', V.fmt_goal(3, 3, [(1, -1)])),
            ('truncated targets', '3 3 2\n1 1\n'), ('truncated mid-target', '3 3 2\n1 1\n2'),
            ('header only', '3 3\n'), ('non-numeric target', '3 3 1\na b\n')]


def random_inputs(kind, count=20):
    """ランダム小入力 (性質 5)。seed 固定。"""
    out = []
    for i in range(count):
        rng = random.Random(5000 + i)
        if kind == 'tour':
            out.append((f'seed={5000 + i}', V.gen_tour(rng, rng.randint(1, 30), span=rng.choice([2, 20, 1000]))))
        elif kind == 'grid':
            h, w = rng.randint(1, 8), rng.randint(1, 8)
            if h * w < 2:
                w = 2
            out.append((f'seed={5000 + i}', V.gen_grid(rng, h, w, rng.randint(0, 30), negative=(i % 3 == 0))))
        else:
            h, w = rng.randint(1, 8), rng.randint(1, 8)
            k = rng.randint(0, min(64, h * w - 1))
            out.append((f'seed={5000 + i}', V.gen_goal(rng, h, w, k)))
    return out


SHORT = {'P_TL': 40}  # 小さい入力は短い時間で十分 (正しさは速さに依らない)


# ---------------------------------------------------------------- テスト
class SampleTest(SampleBase):
    def test_sample_input(self):
        # 性質 1: 入力例で正しい出力。tour は恒等順より短く、grid は予備解以上、goal は greedy 以下。
        self.run_cases([('sample input', n, m, sample_input(s['kind']), {'P_TL': 300})
                        for n, s, m in every_mode()])

    def test_anytime(self):
        # 性質 2: P_TL が 0,1,5 でも (時間切れでも) 正しい出力で、予備解より悪くない。
        cases = []
        for n, s, m in every_mode():
            inp = sample_input(s['kind'])
            for tl in (0, 1, 5):
                cases.append((f'P_TL={tl}', n, m, inp, {'P_TL': tl}))
            if n == 'beam_then_climb':
                for btl in (0, 1):
                    cases.append((f'P_BEAM_TL={btl}', n, m, inp, {'P_TL': 50, 'P_BEAM_TL': btl}))
        self.run_cases(cases)

    def test_edge_inputs(self):
        # 性質 3: 端の入力 (N=1..5・重複点、細い盤・T=0、K=0/1/64・1xN 盤・開始マスの隣の目標)。
        cases = []
        for n, s, m in every_mode():
            for label, inp in edge_inputs(s['kind']):
                cases.append((label, n, m, inp, SHORT))
        self.run_cases(cases)

    def test_malformed_inputs(self):
        # 性質 4: 壊れた入力は終了コードがちょうど 1 (クラッシュやサニタイザの報告ではない)。
        cases = []
        for n, s, m in every_mode():
            for label, inp in malformed_inputs(s['kind']):
                cases.append((label, n, m, inp, SHORT))
        self.run_reject(cases)

    def test_grid_keeps_fallback_on_tie(self):
        # 予備解と同点の答えには置き換えない (厳密に良いときだけ採用)。3x2・T=1 で R (予備解) と D は同点 (8)。
        # D の方が出口が多いので、最後の層の評価値が真の得点でない (出口を足す) と D が採用される。
        # 予備解の得点が真の値より低く登録されていても D が採用される。
        inp = '3 2 1\n5 3\n3 0\n0 0\n'
        cases = [(n, m) for n, s, m in every_mode(kind='grid')]
        results = execute_all([(n, m, inp, {'P_TL': 300}) for n, m in cases])
        for (n, m), (r, _) in zip(cases, results):
            with self.subTest(case=f'{n} {m}'):
                self.verify('grid', inp, r, f'{n} {m}')
                self.assertEqual(r.stdout, 'R\n', f'{n} {m}: the fallback must be kept on a tie')

    def test_random_small(self):
        # 性質 5: ランダムな小入力 20 個ずつ。正しく、予備解より悪くない。
        cases = []
        for n, s, m in every_mode():
            for label, inp in random_inputs(s['kind']):
                cases.append((label, n, m, inp, SHORT))
        self.run_cases(cases)

    def test_determinism(self):
        # 性質 6: 時計に依存しない設定 (SA は P_STEPS、ビームは時間無制限) で 2 回の出力が一致する。
        names = ['sa_tour', 'sa_tour_forward', 'sa_sequence', 'beam_grid', 'beam_goal', 'beam_then_climb']
        keys, cases = [], []
        for n, s, m in every_mode(names=names):
            for rep in range(2):
                keys.append((n, m))
                cases.append((n, m, sample_input(s['kind']), s['det']))
        results = execute_all(cases)
        for i in range(0, len(cases), 2):
            n, m = keys[i]
            with self.subTest(case=f'{n} {m}'):
                a, b = results[i][0], results[i + 1][0]
                self.assertEqual((a.returncode, b.returncode), (0, 0), f'{n} {m}: {tail(a.stderr)}{tail(b.stderr)}')
                self.assertEqual(a.stdout, b.stdout, f'{n} {m}: two runs differ')

    def test_check_mode(self):
        # 性質 7: P_CHECK=1 (差分の点数を再計算と照合) で終了コード 0 (不一致なら 2)。入力例とランダム入力。
        cases = []
        for n, s, m in every_mode(flag='check'):
            cases.append(('sample input', n, m, sample_input(s['kind']), {'P_TL': 300, 'P_CHECK': 1}))
            for label, inp in random_inputs(s['kind'], 10) + edge_inputs(s['kind'])[:10]:
                cases.append((label, n, m, inp, {**SHORT, 'P_CHECK': 1}))
        self.run_cases(cases)

    def test_stats_mode(self):
        # 性質 8: P_STATS=1 でも標準出力は変わらない (統計は標準エラーだけ)。
        cases = []
        for n, s, m in every_mode():
            if n == 'chokudai_grid' and m == 'sanitize':
                continue  # 既定の node 数 (10 万) を sanitize で回すと 20 秒かかる。release で確かめる
            inp = sample_input(s['kind'])
            cases.append((n, m, inp, s['det']))
            cases.append((n, m, inp, {**s['det'], 'P_STATS': 1}))
        results = execute_all(cases)
        for i in range(0, len(cases), 2):
            n, m = cases[i][:2]
            with self.subTest(case=f'{n} {m}'):
                a, b = results[i][0], results[i + 1][0]
                self.assertEqual((a.returncode, b.returncode), (0, 0), f'{n} {m}: {tail(b.stderr)}')
                self.assertEqual(a.stdout, b.stdout, f'{n} {m}: P_STATS=1 changed stdout')
                self.assertEqual(a.stderr, '', f'{n} {m}: stderr without P_STATS')
                if not SAMPLES[n].get('nostats'):
                    self.assertNotEqual(b.stderr, '', f'{n} {m}: P_STATS=1 printed nothing to stderr')

    def test_param_extremes(self):
        # 性質 9: P_WIDTH (ビーム 0,1,2,5000)、chokudai の P_WIDTH (0,1,4) x P_NODES (1,2,80,100万)。
        cases = []
        for n, s, m in every_mode(flag='width'):
            for width in (0, 1, 2, 5000):
                cases.append((f'P_WIDTH={width}', n, m, sample_input(s['kind']), {'P_TL': 300, 'P_WIDTH': width}))
        for n, s, m in every_mode(names=['chokudai_grid']):
            for width in (0, 1, 4):
                for nodes in (1, 2, 80, 1000000):
                    cases.append((f'P_WIDTH={width} P_NODES={nodes}', n, m, sample_input(s['kind']),
                                  {'P_TL': 300, 'P_WIDTH': width, 'P_NODES': nodes}))
        self.run_cases(cases)

    @unittest.skipUnless(common.timing(), '--timing (AHC_TEST_TIMING=1) のときだけ')
    def test_timing(self):
        # 性質 10: 既定の設定 (P_TL なし) で入力例の実行時間が 2.0 秒未満 (release、1 本ずつ実行)。
        slow = []
        for n, s in each():
            r, sec = execute((n, 'release', sample_input(s['kind']), {}))
            self.verify(s['kind'], sample_input(s['kind']), r, f'{n} default')
            if sec >= 2.0:
                slow.append(f'{n}: {sec:.3f} s')
        self.assertEqual(slow, [], 'wall time >= 2.0 s with default parameters: ' + ', '.join(slow))


# ---------------------------------------------------------------- golden
def golden_inputs():
    """golden の入力。(名前, kind, 生成関数 or None)。名前が kind と同じものは samples/inputs/ の入力例。"""
    def tour(n, seed):
        return lambda: V.gen_tour(random.Random(seed), n)

    def grid(h, w, t, seed):
        return lambda: V.gen_grid(random.Random(seed), h, w, t)

    def goal(h, w, k, seed):
        return lambda: V.gen_goal(random.Random(seed), h, w, k)
    return [('tour', 'tour', None), ('tour_r1', 'tour', tour(60, 101)), ('tour_r2', 'tour', tour(150, 102)),
            ('grid', 'grid', None), ('grid_r1', 'grid', grid(10, 10, 60, 201)), ('grid_r2', 'grid', grid(8, 25, 120, 202)),
            ('goal', 'goal', None), ('goal_r1', 'goal', goal(15, 15, 20, 301)), ('goal_r2', 'goal', goal(30, 10, 40, 302))]


UPDATE_HINT = 'intended change? re-run with AHC_UPDATE_GOLDEN=1 and review `git diff ahc/tests/golden`'


class GoldenTest(SampleBase):
    """承認テスト。決定的な設定での標準出力をバイト単位で保存済みの出力と比べる (release、g++)。"""

    def test_golden(self):
        update = os.environ.get('AHC_UPDATE_GOLDEN') == '1'
        GOLDEN.mkdir(exist_ok=True)
        inputs = []  # (名前, kind, テキスト)
        changed = []
        for name, kind, gen in golden_inputs():
            if gen is None:
                text = sample_input(kind)
            else:
                path = GOLDEN / f'{name}.in'
                text = gen()
                if update:
                    if not path.exists() or path.read_text() != text:
                        path.write_text(text)
                        changed.append(path.name)
                else:
                    self.assertTrue(path.exists(), f'{path} is missing; {UPDATE_HINT}')
                    text = path.read_text()
            inputs.append((name, kind, text))
        cases = [(n, 'release', text, s['det']) for n, s in SAMPLES.items()
                 for (_, kind, text) in inputs if kind == s['kind']]
        labels = [(n, name) for n, s in SAMPLES.items() for (name, kind, _) in inputs if kind == s['kind']]
        results = execute_all(cases)
        for (sample, name), (_, _, text, _), (r, _) in zip(labels, cases, results):
            kind = SAMPLES[sample]['kind']
            path = GOLDEN / f'{sample}__{name}.out'
            with self.subTest(golden=path.name):
                self.verify(kind, text, r, f'{sample} on {name}')  # 保存する答えが誤答にならないように
                if update:
                    if not path.exists() or path.read_text() != r.stdout:
                        path.write_text(r.stdout)
                        changed.append(path.name)
                    continue
                self.assertTrue(path.exists(), f'{path} is missing; {UPDATE_HINT}')
                expected = path.read_text()
                if expected != r.stdout:
                    diff = ''.join(difflib.unified_diff(expected.splitlines(True), r.stdout.splitlines(True),
                                                        'golden', 'actual', n=0))
                    self.fail(f'{path.name}: output differs from the golden file\n{tail(diff, 800)}\n{UPDATE_HINT}')
                try:  # 保存してある出力自体も検証する
                    V.judge(kind, text, expected)
                except AssertionError as e:
                    self.fail(f'{path.name}: the golden file itself is not a valid answer: {e}')
        if update:
            print('AHC_UPDATE_GOLDEN: ' + (', '.join(changed) if changed else 'no file changed'))

    def test_golden_files_are_valid(self):
        # golden の出力が誤答でないこと (更新を忘れた/壊れた golden を、実行結果と関係なく検出する)。
        if os.environ.get('AHC_UPDATE_GOLDEN') == '1':
            self.skipTest('updating golden files')
        names = {name: (kind, sample_input(kind) if gen is None else (GOLDEN / f'{name}.in').read_text())
                 for name, kind, gen in golden_inputs() if gen is None or (GOLDEN / f'{name}.in').exists()}
        for sample, s in SAMPLES.items():
            for name, (kind, text) in names.items():
                if kind != s['kind']:
                    continue
                with self.subTest(golden=f'{sample}__{name}.out'):
                    path = GOLDEN / f'{sample}__{name}.out'
                    self.assertTrue(path.exists(), f'{path} is missing; {UPDATE_HINT}')
                    value, baseline = V.judge(kind, text, path.read_text())
                    self.assertFalse(V.worse(kind, value, baseline), f'{path.name}: worse than the fallback')


# ---------------------------------------------------------------- 検証器自身
class ValidatorTest(unittest.TestCase):
    TOUR = '3\n0 0\n3 0\n3 4\n'
    GRID = '2 3 3\n1 2 3\n4 5 6\n'
    GOAL = '3 3 2\n0 2\n2 2\n'

    def test_tour(self):
        self.assertAlmostEqual(V.check_tour(self.TOUR, '0 1 2\n'), 12.0)
        self.assertAlmostEqual(V.identity_tour_length(self.TOUR), 12.0)
        for bad in ('0 1\n', '0 1 1\n', '0 1 3\n', '0 1 2', '0 1 2\n\n', '0\n1\n2\n', ''):
            with self.assertRaises(AssertionError, msg=repr(bad)):
                V.check_tour(self.TOUR, bad)

    def test_grid(self):
        self.assertEqual(V.check_grid(self.GRID, 'RRD\n'), 1 + 2 + 3 + 6)
        self.assertEqual(V.check_grid(self.GRID, 'RLR\n'), 1 + 2)  # 同じマスは 1 回だけ数える
        self.assertEqual(V.grid_fallback_score(self.GRID), 3)
        self.assertEqual(V.grid_fallback_score('2 1 0\n5\n9\n'), 5)
        self.assertEqual(V.grid_fallback_score('2 1 2\n5\n9\n'), 14)
        for bad in ('RR\n', 'RRDD\n', 'RRR\n', 'UDL\n', 'RRX\n', 'RRD', ''):
            with self.assertRaises(AssertionError, msg=repr(bad)):
                V.check_grid(self.GRID, bad)

    def test_goal(self):
        self.assertEqual(V.check_goal(self.GOAL, 'RRDD\n'), 4)
        self.assertEqual(V.check_goal('3 3 0\n', '\n'), 0)
        for bad in ('RRD\n', 'RRDDL\n', 'RRDDLR\n', 'LRRDD\n', 'RRDDD\n', 'RRDD', 'X\n', ''):
            with self.assertRaises(AssertionError, msg=repr(bad)):
                V.check_goal(self.GOAL, bad)
        with self.assertRaises(AssertionError):
            V.check_goal('3 3 0\n', 'R\n')

    def test_goal_greedy(self):
        self.assertEqual(V.goal_greedy_moves('3 3 0\n'), 0)
        self.assertEqual(V.goal_greedy_moves(self.GOAL), 4)
        # (0,2) が近い (距離 2)。(2,2) へはあと 2 手。通りがかりの目標も踏んだことになる。
        self.assertEqual(V.goal_greedy_moves('1 5 2\n0 2\n0 4\n'), 4)
        self.assertEqual(V.goal_greedy_moves('1 5 2\n0 4\n0 2\n'), 4)
        # 距離が同じ (どちらも 2) なら番号の小さい (2,0) が先。そこから (0,2) へ 4 手。
        self.assertEqual(V.goal_greedy_moves('3 3 2\n2 0\n0 2\n'), 2 + 4)

    def test_generators_are_deterministic(self):
        for gen, args in ((V.gen_tour, (5,)), (V.gen_grid, (3, 4, 5)), (V.gen_goal, (3, 4, 5))):
            self.assertEqual(gen(random.Random(7), *args), gen(random.Random(7), *args))
        h, w, targets = V.parse_goal(V.gen_goal(random.Random(1), 9, 9, 64))
        self.assertEqual(len(set(targets)), 64)
        self.assertNotIn((0, 0), targets)


if __name__ == '__main__':
    unittest.main()
