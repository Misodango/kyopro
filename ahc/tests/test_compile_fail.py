"""beam.cpp の「コンパイルできてはいけない使い方」のテスト (構文チェックのみなので --quick でも走る)。

各ケースは bad (コンパイルが失敗すべき) と good (直した版、成功すべき) の対。good が通ることで、
bad の失敗が typo ではなく意図した理由によることを確かめる。診断に must_mention の文字列が入ることも見る。
"""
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


class CompileFail(unittest.TestCase):
    def check_case(self, key):
        bad, good, mention = CASES[key]
        for cxx in common.compilers():
            with self.subTest(case=key, cxx=cxx):
                compile_syntax(good, f'compilefail_{key}_good', cxx)  # 失敗したら CompileError でテスト失敗
                with self.assertRaises(common.CompileError) as cm:
                    compile_syntax(bad, f'compilefail_{key}_bad', cxx)
                # コマンド行にはファイル名 (ケース名) が入るので、'error' を含む診断の行だけを見る。
                errors = '\n'.join(l for l in str(cm.exception).splitlines() if 'error' in l and 'compile failed' not in l)
                self.assertIn(mention, errors)


def _add(key):
    setattr(CompileFail, f'test_{key}', lambda self: self.check_case(key))


for _key in CASES:
    _add(_key)


if __name__ == '__main__':
    unittest.main()
