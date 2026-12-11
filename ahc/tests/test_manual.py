"""templates/20261211-beam-sa-manual.html (説明書) のテスト。

出典: https://github.com/Misodango/kyopro/blob/main/ahc/tests/test_manual.py

載せたコードが samples/ の実物と一致すること、リンクが切れていないこと、説明書の AHC002 の例 3 本と
beam_skeleton.cpp が本当に動いて合法な出力を返すことを確かめる。--quick でも走る (release の g++ だけ、短い時間)。
"""
import html
import random
import re
import unittest
from html.parser import HTMLParser
from pathlib import Path

import common

TEMPLATES = common.templates_dir()
SAMPLES = TEMPLATES / 'samples'
MANUAL = TEMPLATES / '20261211-beam-sa-manual.html'
HOME = common.AHC / 'templates'  # 相対リンクは実際の置き場所から辿る (--templates でコピーを検査するときも)
GITHUB = 'https://github.com/Misodango/kyopro/blob/main/'
N = 50


class Page(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.ids, self.dup_ids, self.hrefs = set(), [], []
        self.codes = []      # (data-file, 中身)
        self.h2_ids = []     # h2 の id (id のない h2 は '')
        self.toc_ids = []    # nav.mb-toc の直下の ol > li > a のリンク先
        self.bad_code = []   # 言語クラスのない pre > code
        self._pre = None     # data-file つきの pre の中なら [file, 文字列のリスト]
        self._nav = 0        # nav.mb-toc の中なら 1、その ol の深さを _ol で数える
        self._ol = 0
        self._li = 0         # nav 内で、直下の li の中にいる深さ
        self._stack = []
        self._prev = None
    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if 'id' in a:
            (self.dup_ids if a['id'] in self.ids else []).append(a['id'])
            self.ids.add(a['id'])
        if tag == 'a' and 'href' in a:
            self.hrefs.append(a['href'])
            if self._nav and self._ol == 1 and a['href'].startswith('#'):
                self.toc_ids.append(a['href'][1:])
        if tag == 'h2':
            self.h2_ids.append(a.get('id', ''))
        if tag == 'nav' and 'mb-toc' in (a.get('class') or '').split():
            self._nav = 1
        if self._nav and tag == 'ol':
            self._ol += 1
        if tag == 'pre' and 'data-file' in a:
            self._pre = [a['data-file'], []]
        if tag == 'pre':
            self._prev = 'pre'
        elif tag == 'code' and self._prev == 'pre':
            cls = (a.get('class') or '').split()
            if not any(c.startswith('language-') or c == 'nohighlight' for c in cls):
                self.bad_code.append(self.getpos()[0])
            self._prev = None
        else:
            self._prev = None
    def handle_endtag(self, tag):
        if tag == 'pre' and self._pre:
            self.codes.append((self._pre[0], ''.join(self._pre[1])))
            self._pre = None
        if self._nav and tag == 'ol':
            self._ol -= 1
        if tag == 'nav' and self._nav:
            self._nav = 0
    def handle_data(self, data):
        if self._pre:
            self._pre[1].append(data)


def parse():
    p = Page()
    p.feed(MANUAL.read_text(encoding='utf-8'))
    return p


def ids_of(path):
    p = Page()
    p.feed(path.read_text(encoding='utf-8'))
    return p.ids


class StaticTest(unittest.TestCase):
    def test_code_matches_samples(self):
        page = parse()
        self.assertGreaterEqual(len(page.codes), 4)
        for name, text in page.codes:
            with self.subTest(file=name):
                f = SAMPLES / name
                self.assertTrue(f.is_file(), f'samples/{name} がない')
                self.assertEqual(text, f.read_text(encoding='utf-8'))

    def test_ids_unique(self):
        self.assertEqual(parse().dup_ids, [])

    def test_toc_matches_h2(self):
        page = parse()
        self.assertNotIn('', page.h2_ids)
        self.assertEqual(sorted(page.h2_ids), sorted(page.toc_ids))

    def test_code_has_language(self):
        self.assertEqual(parse().bad_code, [])

    def test_links(self):
        page = parse()
        for h in page.hrefs:
            with self.subTest(href=h):
                if h.startswith('#'):
                    self.assertIn(h[1:], page.ids)
                elif h.startswith(GITHUB):
                    path = h[len(GITHUB):].split('#')[0]
                    self.assertTrue((common.REPO / path).exists(), path)
                elif re.match(r'[a-z]+:', h):
                    pass  # 外のサイト
                else:
                    path, _, frag = h.partition('#')
                    f = (HOME / path).resolve()
                    self.assertTrue(f.is_file(), h)
                    if frag:
                        self.assertIn(frag, ids_of(f))


def make_ahc002(seed):
    """AHC002 形式の入力と、タイル番号・得点を返す。"""
    rng = random.Random(seed)
    tid = [[-1] * N for _ in range(N)]
    m = 0
    for i in range(N):
        for j in range(N):
            if tid[i][j] >= 0:
                continue
            opts = ['1']
            if j + 1 < N and tid[i][j + 1] < 0:
                opts.append('h')
            if i + 1 < N:
                opts.append('v')
            o = rng.choice(opts)
            tid[i][j] = m
            if o == 'h':
                tid[i][j + 1] = m
            elif o == 'v':
                tid[i + 1][j] = m
            m += 1
    perm = list(range(m))
    rng.shuffle(perm)
    tid = [[perm[x] for x in row] for row in tid]
    pts = [[rng.randint(0, 99) for _ in range(N)] for _ in range(N)]
    si, sj = rng.randrange(N), rng.randrange(N)
    text = f'{si} {sj}\n' + ''.join(' '.join(map(str, r)) + '\n' for r in tid) \
        + ''.join(' '.join(map(str, r)) + '\n' for r in pts)
    return text, tid, pts, (si, sj)


def check_path(out, tid, pts, start):
    """出力が盤内を動き、同じタイルを 2 度踏まないことを確かめて得点を返す。"""
    s = out.strip()
    assert s and set(s) <= set('UDLR'), f'bad output: {s[:50]!r}'
    i, j = start
    seen = {tid[i][j]}
    score = pts[i][j]
    d = {'U': (-1, 0), 'D': (1, 0), 'L': (0, -1), 'R': (0, 1)}
    for k, c in enumerate(s):
        i, j = i + d[c][0], j + d[c][1]
        assert 0 <= i < N and 0 <= j < N, f'out of board at {k}'
        assert tid[i][j] not in seen, f'tile {tid[i][j]} again at {k}'
        seen.add(tid[i][j])
        score += pts[i][j]
    return score


EXAMPLES = ['beam_ahc002', 'beam_ahc002_penalty', 'beam_ahc002_trace']


class RunTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        names = EXAMPLES + ['beam_skeleton']
        res = common.compile_many([dict(source=SAMPLES / f'{n}.cpp', name=f'manual_{n}', mode='release')
                                   for n in names])
        cls.bins = dict(zip(names, res))

    def binary(self, name):
        b = self.bins[name]
        if isinstance(b, Exception):
            self.fail(str(b))
        return b

    def test_ahc002_examples(self):
        cases = [make_ahc002(s) for s in (1, 2, 3)]
        for name in EXAMPLES:
            for k, (text, tid, pts, start) in enumerate(cases):
                with self.subTest(example=name, input=k):
                    r = common.run([self.binary(name)], input=text,
                                   env={'P_TL': 300, 'P_WIDTH': 50}, timeout=60)
                    self.assertEqual(r.returncode, 0, r.stderr[-1000:])
                    try:
                        score = check_path(r.stdout, tid, pts, start)
                    except AssertionError as e:
                        self.fail(str(e))
                    self.assertGreater(score, 0)

    def test_skeleton(self):
        for L, T, pts in [(5, 4, [3, 1, 4, 1, 5]), (2, 7, [0, 9]), (6, 1, [1, 2, 3, 4, 5, 6])]:
            with self.subTest(L=L, T=T):
                inp = f'{L} {T}\n' + ' '.join(map(str, pts)) + '\n'
                r = common.run([self.binary('beam_skeleton')], input=inp, env={'P_TL': 300}, timeout=60)
                self.assertEqual(r.returncode, 0, r.stderr[-1000:])
                s = r.stdout.strip()
                self.assertEqual(len(s), T)
                self.assertTrue(set(s) <= set('LR'))
                pos = 0
                for c in s:
                    pos += 1 if c == 'R' else -1
                    self.assertTrue(0 <= pos < L)


if __name__ == '__main__':
    unittest.main()
