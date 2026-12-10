# ahc/tests

`ahc/templates/` の貼り付けテンプレートのテスト。標準ライブラリだけの Python (unittest) と、ヘッダ 1 つの C++ テストでできている。

## 何をテストしているか

| ファイル | 内容 |
|---|---|
| `common.py` | 共通部品 (コンパイルのキャッシュ・並列ビルド・実行・bundle の呼び出し) |
| `cpp/check.hpp` | C++ 用の小さなテストフレームワーク (`TEST` / `CHECK_*` / `REQUIRE` / `ScopedEnv`) |
| `cpp/test_framework.cpp` | `check.hpp` 自身のテスト |
| `cpp/test_sa.cpp` | `templates/sa.cpp` のテスト (param/tuned/Rng/accept と素朴な判定式の等価性/anneal のスケジュール/search_forward/search_reversible/weighted_index/UndoLog) |
| `test_cpp_units.py` | `cpp/test_*.cpp` を sanitize+g++ / release+g++ / release+clang++ でビルドして実行 (ファイルごとに `test_xxx` メソッドを動的生成。選んだファイルだけビルドする) |
| `test_bundle.py` | `templates/scripts/bundle.py` (include 展開、`#pragma once` 除去、`--acc`、samples) |

テストを足したらこの表にも 1 行足す。

## 実行

```bash
python3 ahc/tests/run_all.py              # 全部
python3 ahc/tests/run_all.py --quick      # g++ のみ・軽量
python3 ahc/tests/run_all.py --timing     # 時間計測系のテストも
python3 ahc/tests/run_all.py -k bundle -v # id に bundle を含むものだけ (-k は複数可)
python3 ahc/tests/run_all.py -k sa -v     # C++ テスト 1 ファイル (cpp/test_sa.cpp) だけビルドして実行。-k cpp_units で C++ 全部
python3 ahc/tests/run_all.py --clean      # build/ を消して最初から
python3 ahc/tests/run_all.py --templates /path/to/copy   # 手を入れたコピーを検査 (AHC_TEMPLATES_DIR)
```

ビルド結果は `ahc/tests/build/` に内容ハッシュで残る (gitignore 済み)。2 回目以降は変更のあったものだけコンパイルされる。

## 必要なもの

- g++ (C++20)。clang++ と AtCoder Library は無くてもよい (clang++ が無ければ g++ だけ、ライブラリが無ければ空の stub を使う)。
- ライブラリの場所は `AC_LIBRARY`、無ければ `ac-library/`、`~/ac-library`、`~/kyopro/ac-library`、`/opt/ac-library` の順に探す。
- LeakSanitizer が動かない環境があるので、`ASAN_OPTIONS=detect_leaks=0` を (未設定なら) 自動で付ける。`P_*` 環境変数は実行前に消す。

## C++ のテストを足す

`ahc/tests/cpp/test_xxx.cpp` を作る。`check.hpp` とテンプレートを名前で include して `TEST(...)` を書く。

```cpp
#include "check.hpp"
#include "beam.cpp"

TEST(beam_basic) {
    CHECK_EQ(1 + 1, 2);
}
```

include パスは `templates/` と `tests/cpp/` が通してある。単体で動かすなら `./a.out [名前の一部]` / `./a.out --list`。

## Python のテストを足す

`ahc/tests/test_xxx.py` に `unittest.TestCase` を書き、`import common` で共通部品を使う。
コンパイルは `common.compile_cpp(...)` / `common.compile_many([...])`、実行は `common.run(...)`。
