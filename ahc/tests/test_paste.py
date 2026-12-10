"""テンプレートを acc/cpp/main.cpp の `// clang-format on` の下に貼った形のテスト。

コンテスト中は手で貼るので、bundle.py を通さない生のテキストでもコンパイルできること、
acc の定義 (using namespace std/atcoder, マクロ) とぶつからないこと、貼っても動作が変わらないことを調べる。
"""
import re
import unittest
from pathlib import Path

import common

TEMPLATES = common.templates_dir()
SAMPLES = TEMPLATES / 'samples'
ACC_MAIN = common.REPO / 'acc' / 'cpp' / 'main.cpp'
# 手で貼るファイル (この順に全部貼るケースもある)
PASTE_FILES = ['sa.cpp', 'beam.cpp', 'chokudai.cpp', 'arg_index.hpp', 'route_moves.hpp', 'contest_start.hpp']
MAIN = 'int main() {}\n'


def configs():
    """(cxx, std, local) の全組み合わせ。quick は c++20 のみ。"""
    stds = ['c++20'] if common.quick() else ['c++20', 'c++23']
    return [(cxx, std, local) for cxx in common.compilers() for std in stds for local in (False, True)]


def label(cxx, std, local):
    return f'{cxx} {std}{" LOCAL" if local else ""}'


def raw(name):
    return (TEMPLATES / name).read_text(encoding='utf-8')


def source_with_head(body):
    return common.acc_head() + body


class PasteBase(unittest.TestCase):
    def build_all(self, cases, syntax_only=True):
        """cases: [(case 名, C++ ソース)]。全設定を 1 回の compile_many でビルドし、失敗を subTest ごとに報告する。"""
        jobs, keys = [], []
        for case, text in cases:
            for cxx, std, local in configs():
                jobs.append(dict(source=text, name='paste_' + re.sub(r'\W', '_', case), mode='release', cxx=cxx,
                                 std=std, extra=common.acc_include_flags() + (['-DLOCAL'] if local else []),
                                 syntax_only=syntax_only))
                keys.append((case, label(cxx, std, local)))
        for (case, cfg), res in zip(keys, common.compile_many(jobs)):
            with self.subTest(case=case, config=cfg):
                if isinstance(res, Exception):
                    self.fail(str(res))


class RawPasteTest(PasteBase):
    def test_raw_each_file(self):
        # 手で貼る = 生のテキスト。ファイルごとに subTest (ヘッダの `#pragma once` 警告などで名前が出る)。
        self.build_all([(name, source_with_head(raw(name) + '\n' + MAIN)) for name in PASTE_FILES])

    def test_raw_all_together(self):
        # 全部を順に貼っても (名前空間・インクルードガードが衝突せず) コンパイルできる。
        body = ''.join(raw(n) + '\n' for n in PASTE_FILES)
        self.build_all([('all_six', source_with_head(body + MAIN))])

    def test_samples_bundled_with_acc(self):
        # サンプルを bundle.py --acc 相当で結合した形 (提出物そのもの) がコンパイルできる。
        samples = sorted(SAMPLES.glob('*.cpp'))
        self.assertGreaterEqual(len(samples), 7)
        self.build_all([(p.name, common.bundle(p, acc=True)) for p in samples])


# --- 貼った後の動作が acc の有無で変わらない ------------------------------------------------------------------

SAMPLE_RUNS = [  # (サンプル, 入力, 環境変数)
    ('beam_grid.cpp', 'grid.txt', {'P_TL': '100000'}),
    ('beam_goal.cpp', 'goal.txt', {'P_TL': '100000'}),
    ('chokudai_grid.cpp', 'grid.txt', {'P_TL': '100000'}),
    ('sa_tour.cpp', 'tour.txt', {'P_STEPS': '20000', 'P_TL': '100000'}),
    ('sa_sequence.cpp', 'goal.txt', {'P_STEPS': '20000', 'P_TL': '100000'}),
]


class BehaviourTest(unittest.TestCase):
    def test_acc_does_not_change_output(self):
        # acc の head (using namespace std, マクロ, min/max の再定義) を付けても標準出力が 1 バイトも変わらない。
        jobs, keys = [], []
        for name, _, _ in SAMPLE_RUNS:
            p = SAMPLES / name
            jobs.append(dict(source=p, name='paste_plain_' + p.stem, mode='release', cxx='g++'))
            jobs.append(dict(source=common.bundle(p, acc=True), name='paste_acc_' + p.stem, mode='release',
                             cxx='g++', extra=common.acc_include_flags()))
            keys.append(name)
        res = common.compile_many(jobs)
        for i, (name, inp, env) in enumerate(SAMPLE_RUNS):
            with self.subTest(sample=name):
                for r in res[2 * i:2 * i + 2]:
                    if isinstance(r, Exception):
                        self.fail(str(r))
                data = (SAMPLES / 'inputs' / inp).read_text()
                plain = common.run([res[2 * i]], input=data, env=env, timeout=120)
                acc = common.run([res[2 * i + 1]], input=data, env=env, timeout=120)
                self.assertEqual(plain.returncode, 0, plain.stderr[-2000:])
                self.assertEqual(acc.returncode, 0, acc.stderr[-2000:])
                self.assertTrue(plain.stdout.strip(), 'no output')
                self.assertEqual(plain.stdout, acc.stdout)


# --- using namespace を貼った後に書いても曖昧にならない ---------------------------------------------------------

BEAM_MAIN = r'''
using namespace ahc_beam;
struct BState { int x = 0; Hash hash = 0; };
int main() {
    if (param("NOPE", 5) != 5 || positive_param("NOPE", 3) != 3) return 10;
    Timer timer;
    Options opt{.depth = 4, .width = 3, .deadline = timer.deadline(1e9)};
    BState root;
    auto generate = [&](BState const& s, int, int, auto emit) {
        for (int d = 0; d < 2; ++d) {
            int nx = s.x * 2 + d;
            emit(double(nx), Hash(nx + 1) * 0x9E3779B97F4A7C15ULL, d);
        }
    };
    auto apply = [&](BState& s, int, auto const& c) { s.x = s.x * 2 + c.move; s.hash = c.hash; };
    auto run = [&](int width) { opt.width = width; return search<int, double>(root, opt, generate, apply); };
    auto best = try_widths({1, 3}, run);
    auto typed = try_widths<int, double>({1, 3}, run);
    Candidate<int, double> cand{1.0, 2, 0, 3};
    if (cand.move != 3) return 11;
    if (best.passes != 2 || typed.passes != 2) return 12;
    if (best.best_rank != 15.0 || best.path != std::vector<int>({1, 1, 1, 1})) return 13;
    return 0;
}
'''

SA_MAIN = r'''
using namespace ahc_sa;
struct SMove { int to; long long delta; };
struct SState {
    int x = 0; long long score = -10;
    int answer() const { return x; }
    std::optional<SMove> propose(Rng& rng) {
        int nx = x + (rng.index(2) ? 1 : -1);
        return SMove{nx, -std::abs(nx - 10) - score};
    }
    void apply(SMove const& m) { x = m.to; score += m.delta; }
};
int main() {
    if (param("NOPE", 5) != 5) return 10;
    Timer timer;
    Rng rng;
    Config cfg = tuned(1e9, 2.0, 0.1);
    cfg.steps = 3000;
    Stats stats;
    SState s;
    int best = search_forward(s, timer, cfg, rng, stats);
    if (stats.attempts != 3000 || best != 10) return 11;
    int calls = 0;
    anneal(timer, Config{1e9, 1.0, 0.1, 1, 50}, [&](double) { ++calls; });
    if (calls != 50) return 12;
    if (!accept(1.0, 1.0, rng) || accept(-1.0, 0.0, rng)) return 13;
    if (weighted_index(rng, std::array<unsigned, 3>{1, 1, 1}) >= 3) return 14;
    return 0;
}
'''

CHOKUDAI_MAIN = r'''
using namespace ahc_chokudai;
struct CState { int x = 0; };
int main() {
    if (param("NOPE", 5) != 5) return 10;
    Timer timer;
    CState root;
    auto generate = [&](CState const& s, int, auto emit) {
        for (int d = 0; d < 2; ++d) {
            int nx = s.x * 2 + d;
            emit(d, Key(nx + 1) * 0x9E3779B97F4A7C15ULL, (long long)(nx), double(nx));
        }
    };
    auto apply = [&](CState& s, int d, Key, long long) { s.x = s.x * 2 + d; };
    Stats stats;
    Answer<int, long long> fallback{{0, 0, 0}, 0};
    auto answer = search<double>(root, timer, tuned(3), fallback, generate, apply, stats);
    if (answer.moves != std::vector<int>({1, 1, 1})) return 11;
    return answer.score == 7 ? 0 : 12;
}
'''


class UsingDirectiveTest(unittest.TestCase):
    def test_using_namespace_after_paste(self):
        # acc の `using namespace std/atcoder` の下に、名前空間ごとに using namespace を足して無修飾で呼ぶ。
        # (ahc_sa と ahc_beam は Timer/Rng/Stats/param が重複するので 1 つずつ別の翻訳単位にする。)
        cases = [('beam', 'beam.cpp', BEAM_MAIN), ('sa', 'sa.cpp', SA_MAIN), ('chokudai', 'chokudai.cpp', CHOKUDAI_MAIN)]
        jobs, keys = [], []
        for case, f, main in cases:
            for cxx in common.compilers():
                jobs.append(dict(source=source_with_head(raw(f) + '\n' + main), name=f'paste_using_{case}',
                                 mode='release', cxx=cxx, extra=common.acc_include_flags()))
                keys.append((case, cxx))
        for (case, cxx), res in zip(keys, common.compile_many(jobs)):
            with self.subTest(case=case, cxx=cxx):
                if isinstance(res, Exception):
                    self.fail(str(res))
                r = common.run([res], timeout=60)
                self.assertEqual(r.returncode, 0, f'exit {r.returncode}\n{r.stderr[-2000:]}')


# --- acc のマクロとテンプレの識別子が衝突しない -----------------------------------------------------------------

def strip_comments_and_strings(text):
    """コメントと文字列・文字リテラルを空白にする (行数は保つ)。"""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        two = text[i:i + 2]
        if two == '//':
            while i < n and text[i] != '\n':
                i += 1
        elif two == '/*':
            end = text.find('*/', i + 2)
            end = n if end < 0 else end + 2
            out.append(re.sub(r'[^\n]', ' ', text[i:end]))
            i = end
        elif c == '"' or (c == "'" and not (i > 0 and text[i - 1].isalnum())):
            j = i + 1
            while j < n and text[j] != c and text[j] != '\n':
                j += 2 if text[j] == '\\' else 1
            out.append(' ' * (min(j, n - 1) + 1 - i))
            i = j + 1
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def acc_macros():
    """acc の main.cpp の `#define NAME` から {名前: 関数形式か} (cerr は別扱いなので除く)。"""
    macros = {}
    for m in re.finditer(r'^[ \t]*#[ \t]*define[ \t]+(\w+)(\()?', common.acc_head(), re.M):
        macros.setdefault(m.group(1), bool(m.group(2)))
    macros.pop('cerr', None)  # `cerr << "\033[33m"` を前置するだけなので std::cerr << ... は許す
    return macros


def find_collisions(text, macros):
    """strip 済みテキストで macros の名前を使っている (行番号, 名前) を返す。"""
    hits = []
    for lineno, line in enumerate(strip_comments_and_strings(text).splitlines(), 1):
        if re.match(r'\s*#\s*include\b', line):
            continue
        for name, function_like in macros.items():
            if re.search(rf'\b{name}\b' + (r'\s*\(' if function_like else ''), line):
                hits.append((lineno, name))
    return hits


class MacroCollisionTest(unittest.TestCase):
    def test_extracted_macros(self):
        expected_object = {'pb', 'fi', 'se'}
        expected_function = {'all', 'rall', 'YESNO', 'yesno', 'YesNo', 'reps', 'rep', 'LL', 'STR', 'debug'}
        macros = acc_macros()
        self.assertEqual({k for k, v in macros.items() if not v} & expected_object, expected_object)
        self.assertEqual({k for k, v in macros.items() if v} & expected_function, expected_function)

    def test_scanner_detects_planted_collision(self):
        macros = acc_macros()
        text = 'int a; // rep(i, n)\nconst char* s = "all(x)";\nstd::cerr << 1;\nint pb = 0;\nauto v = all (x);\n'
        self.assertEqual(find_collisions(text, macros), [(4, 'pb'), (5, 'all')])

    def test_templates_do_not_use_acc_macros(self):
        macros = acc_macros()
        for name in ['sa.cpp', 'beam.cpp', 'chokudai.cpp', 'arg_index.hpp', 'route_moves.hpp', 'contest_start.hpp']:
            with self.subTest(file=name):
                hits = find_collisions(raw(name), macros)
                self.assertEqual(hits, [], '\n'.join(f'{TEMPLATES / name}:{ln}: uses acc macro {m}' for ln, m in hits))


if __name__ == '__main__':
    unittest.main()
