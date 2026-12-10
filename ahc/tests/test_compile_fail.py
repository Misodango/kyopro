"""beam.cpp の「コンパイルできてはいけない使い方」のテスト (構文チェックのみなので --quick でも走る)。

各ケースは bad (コンパイルが失敗すべき) と good (直した版、成功すべき) の対。good が通ることで、
bad の失敗が typo ではなく意図した理由によることを確かめる。診断に must_mention の文字列が入ることも見る。
"""
import re
import unittest

import common

PRELUDE = r'''
#include "beam.cpp"
#include <cstddef>
using namespace ahc_beam;
struct Mv { int v = 0; };
struct Board { int x = 0; };
'''

SEARCH = PRELUDE + r'''
int main() {
    Board root;
    Options opt;
    auto generate = [](Board const&, int, int, auto&& emit) { emit(1.0, Hash{1}, Mv{}); };
    auto apply = [](Board&, int, auto const&) {};
    auto result = %s(root, opt, generate, apply);
    (void)result;
}
'''

TRY_WIDTHS = PRELUDE + r'''
int main() {
    auto run = [](int) { Result<int, double> r; return r; };
    auto best = %s({1, 2}, run);
    (void)best;
}
'''

ENDPOINT = PRELUDE + r'''
int main() {
    auto endpoint = [](auto const& c) { return static_cast<std::size_t>(c.hash %% 10); };
    %s
    (void)admit;
}
'''

CASES = {
    # R1: search に Rank の既定値は無い (以前は黙って int になり rank が丸められた)。
    'search_without_rank': (SEARCH % 'search<Mv>', SEARCH % 'search<Mv, double>', 'search'),
    # R2: try_widths の型引数は run の結果と一致していなければならない。
    'try_widths_wrong_rank': (TRY_WIDTHS % 'try_widths<int, int>', TRY_WIDTHS % 'try_widths<int, double>', 'try_widths'),
    'try_widths_wrong_action': (TRY_WIDTHS % 'try_widths<long, double>', TRY_WIDTHS % 'try_widths<int, double>', 'try_widths'),
    # R5: admission は一時オブジェクトに対して呼べない (this がぶら下がる)。名前付きなら呼べる。
    'endpoint_admission_on_temporary': (
        ENDPOINT % 'auto admit = EndpointDiversity<2>(10).admission(endpoint);',
        ENDPOINT % 'EndpointDiversity<2> diversity(10);\n    auto admit = diversity.admission(endpoint);',
        'admission'),
}


def compile_syntax(src, name, cxx):
    return common.compile_cpp(src, name, cxx=cxx, syntax_only=True, include_dirs=[common.templates_dir()])


DIAG = re.compile(r'^.*?:\d+:(?:\d+:)? (?:error|note): (.*)$')


def diagnostics(exc) -> str:
    """CompileError から、`error:` / `note:` の診断本文だけを取り出す (行頭のファイル名と行:列は捨てる)。

    行頭の `build/src/compilefail_<case>_bad-<key>.cpp:行:列:` はケース名を含み、mention の語
    (search, try_widths, admission) をそれだけで含んでしまうため。g++ は呼び出し先の名前を note に出す。
    コマンド行 (compile failed: ...) と、ソースの引用行も見ない。
    """
    return '\n'.join(m.group(1) for m in map(DIAG.match, str(exc).splitlines()) if m)


class CompileFail(unittest.TestCase):
    def check_case(self, key):
        bad, good, mention = CASES[key]
        for cxx in common.compilers():
            with self.subTest(case=key, cxx=cxx):
                compile_syntax(good, f'compilefail_{key}_good', cxx)  # 失敗したら CompileError でテスト失敗
                with self.assertRaises(common.CompileError) as cm:
                    compile_syntax(bad, f'compilefail_{key}_bad', cxx)
                self.assertIn(mention, diagnostics(cm.exception))


class DiagnosticsFilter(unittest.TestCase):
    def test_unrelated_error_in_a_bad_source_does_not_satisfy_mention(self):
        for key, (bad, _good, mention) in CASES.items():
            # bad を、全く別の誤り (未宣言の関数) だけを持つソースに差し替える。ファイル名は同じ命名規則
            unrelated = PRELUDE + 'int main() { totally_unrelated_error(); }\n'
            for cxx in common.compilers():
                with self.subTest(case=key, cxx=cxx):
                    with self.assertRaises(common.CompileError) as cm:
                        compile_syntax(unrelated, f'compilefail_{key}_bad', cxx)
                    self.assertIn(mention, str(cm.exception))  # 以前の見方 (パス込み) ではすり抜けていた
                    self.assertNotIn(mention, diagnostics(cm.exception))


def _add(key):
    setattr(CompileFail, f'test_{key}', lambda self: self.check_case(key))


for _key in CASES:
    _add(_key)


if __name__ == '__main__':
    unittest.main()
