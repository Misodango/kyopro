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
| `cpp/test_beam.cpp` | `templates/beam.cpp` のテスト (合成問題と素朴な参照実装の照合: UniqueHash / 何でも通す admit / hash dedup の custom admit / EndpointDiversity、重複 hash が多い場合の shortlist、deadline / finish_margin、親のループ途中や最後の apply 中の時間切れ、try_widths の型推論と選択、param/Rng/Zobrist/UniqueHash(stamp 一周)/restore/Stats、重複 hash の作業量 (`stats.duplicates` の上限。全ビルドで決定的)、最適化ビルドのみ重複 hash の性能ガード) |
| `cpp/test_chokudai.cpp` | `templates/chokudai.cpp` のテスト (盤面問題・位置だけの DP 問題を全探索/DP と比較、支配と再展開、width ごとの展開順、予備解と引数検証、node_cap、State/Action の型、tuned/param、時間、盤面が大きいときの終了時間の見積もり、State の破棄は次回の呼び出しの冒頭、小数の優先度) |
| `cpp/test_helpers.cpp` | `arg_index.hpp` / `route_moves.hpp` / `contest_start.hpp` のテスト (argmin/argmax と NaN、best_ordered_insertion を全探索と比較、insert_pair、include guard の二重 include、contest_start の Timer) |
| `test_compile_fail.py` | コンパイルできてはいけない使い方 (`search<Move>` の Rank 省略、`try_widths` の型引数の不一致、`EndpointDiversity::admission` を一時オブジェクトに呼ぶ) が失敗し、直した版が通ること。診断は `error:` / `note:` の本文だけを見る (ファイル名にケース名が入るため)。構文チェックのみなので `--quick` でも走る |
| `validators.py` | samples/ の例題 (巡回路・グリッド・目標を踏む) の入力生成と出力検証 (C++ と独立な純 Python) |
| `test_samples.py` | `templates/samples/` の例題 7 本 (説明書の AHC002 の例と beam_skeleton.cpp は `test_manual.py`) を release (+ sanitize) でビルドして走らせる end-to-end テスト。入力例・anytime (P_TL 0/1/5)・端の入力・壊れた入力 (終了コード 1)・同点で予備解を保つこと・ランダム小入力・決定性・P_CHECK/P_STATS・パラメータの両端・時間 (`--timing`)・golden |
| `golden/` | `test_samples.py` の承認テスト用。`<sample>__<input>.out` が期待する標準出力、`*.in` が生成済みのランダム入力 |
| `test_paste.py` | テンプレを acc/cpp/main.cpp の `// clang-format on` の下に貼った形のテスト (生のテキストの貼り付け・6 個全部の貼り付け・サンプルの bundle --acc を g++/clang++ × c++20/23 × LOCAL の有無でコンパイル、acc の有無で出力が変わらないこと、各名前空間の `using namespace` 後の無修飾呼び出し、acc のマクロとの名前衝突の検査) |
| `test_originals.py` | 元のテンプレート (ahc/sa.cpp, beam.cpp, chokudai.cpp) を `bash ahc/check.sh` で検査 (本物の AtCoder Library が要る。quick では省略) |
| `test_tools.py` | `ahc/run.py` と `ahc/tune.py` を偽のコンテストディレクトリ (偽の a.out / vis / tester) で動かすテスト (seed や K=V の解析、指数表記のスコア、時間切れでプロセスグループごと終了、実行前の引数検査、tune の探索範囲の検査と表示) |
| `test_run_all.py` | `run_all.py -k` が 1 本も選ばないと非 0 (終了コード 2) で終わること、-k が大文字小文字を区別する部分一致であること、ビルドキャッシュの鍵が `include/` と AtCoder Library の内容も見ること、`mutate.py` の分類 (選択ゼロ・コンパイルできない変異は killed でなく error、`expect_compile_error`、等価変異の stale、`AHC_UPDATE_GOLDEN` を子に渡さない) と、SIGINT / SIGTERM で子を残さず 130 / 143 で終わること |
| `test_mem_limit.py` | `common.run()` のメモリ上限 (通常ビルドは `ulimit -v`、サニタイザ付きは `hard_rss_limit_mb`、0 で無効、ASAN_OPTIONS の追記) と、標準入出力・終了コード・タイムアウトが素通しであること (タイムアウト後は、バイナリが出した pid そのものが消えていることを見る) |
| `test_manual.py` | `templates/20261211-beam-sa-manual.html` のテスト (載せたコード `pre[data-file]` が samples の同名ファイルと一致、ページ内・相対・GitHub のリンクの行き先と id の重複、AHC002 の例 3 本を乱数入力で走らせて出力が合法で得点が正、beam_skeleton.cpp の出力の長さと文字) |
| `run_all.py` | 上のテストの入口 (下の「実行」) |
| `mutate.py` | ミューテーションテスト。テンプレートに現実的なバグを 1 つずつ入れて、テストが落ちるか確かめる (下の「ミューテーションテスト」) |

テストを足したらこの表にも 1 行足す。

## golden (承認テスト) の更新

`test_samples.py` の `GoldenTest` は、決定的な設定 (SA は `P_STEPS=20000 P_TL=100000`、ビーム・chokudai は `P_TL=100000`) で
各例題を走らせ、標準出力を `ahc/tests/golden/<sample>__<input>.out` とバイト単位で比べる。テンプレートの出力が変わる
修正のときだけ、意図を確かめてから更新する。

```bash
AHC_UPDATE_GOLDEN=1 python3 ahc/tests/run_all.py -k GoldenTest
git diff ahc/tests/golden     # 差分を見て、悪化していないか確かめてからコミットする
```

更新時も、出力が検証器 (validators.py) を通ることは確かめる。ランダム入力 (`golden/*.in`) も同時に書き直される。

## ミューテーションテスト

テストが本当にバグを捕まえられるかを確かめる。`mutate.py` は `ahc/templates/` を `ahc/tests/build/mutants/<name>/templates` にコピーして
1 か所だけ書き換え (変異)、`run_all.py --quick --templates <コピー> -k <その変異を殺すはずのテスト>` を走らせる。テストが落ちれば killed (狙い通り)、
通れば SURVIVED (テスト不足か、挙動が変わらない等価変異)。変異は `mutate.py` の `MUTATIONS` に `old` / `new` / `tests` / `why` で書いてある。

```bash
python3 ahc/tests/mutate.py                   # 全部 (3 並列で、この環境では約 14〜16 分。最後に要約を出す)
python3 ahc/tests/mutate.py --list            # 変異の一覧
python3 ahc/tests/mutate.py -k beam -k sa_    # 名前に含まれる文字列で絞る (複数可)
python3 ahc/tests/mutate.py -j 3 --timeout 300
python3 ahc/tests/mutate.py -k reg_ --tests test_cpp_units   # その変異の -k パターンを置き換える (別のテストが殺せるかを調べる)
```

終了コードは、全ての非等価変異が killed なら 0。SURVIVED / stale / error があれば 1。
(`-k` が 1 本も選ばなかった変異は、run_all.py が終了コード 2 を返すので killed ではなく error になる。)

- **SURVIVED になったら**: その変異が表すバグを捕まえるテストを、`MUTATIONS` の `tests` が指すファイルに足す (既存のテストは弱めない)。
  どんな入力でも出力・副作用が変わらないと言えるなら `equivalent=True` にして、理由を `why` に書く (実行されない)。
- **stale になったら** (テンプレートを直して `old` の文字列が 1 回ちょうど見つからなくなった): `old` を今のコードに合わせて直す。
  その変異が表す箇所が無くなったなら、変異を消す前に、同じ種類のバグを入れられる別の箇所が無いか確かめる。
- **コンパイルできない変異**: `run_all.py` の出力にビルド失敗 (`compile failed: ...`) が出た変異は、狙った挙動のテストが走っていないので
  killed ではなく error (`the mutant does not compile`) になる。`-Werror` の未使用警告などで意図せず落ちていないか、`--keep` で
  `ahc/tests/build/mutants/<name>/log.txt` を見て確かめる。コンパイルエラーで落とすのが狙いの変異 (`reg_guard_*` の `#pragma once` + `-Werror`、
  `reg_try_widths_deduction` の static_assert) だけ `expect_compile_error=True` を付ける。そう付けた変異がコンパイルエラーで killed になると、
  行に `[compile error]` が付き、最後に一覧が出る。
- 等価変異 (`equivalent=True`) は実行しないが、`old` が 1 回ちょうど見つからなくなったら stale になる (等価の根拠が古くなったことに気づける)。
- Ctrl-C (SIGINT / SIGTERM / SIGHUP) で、走っている `run_all.py` をプロセスグループごと殺し、未着手の変異を取り消し、「中断」を出して 128+シグナル番号 (Ctrl-C なら 130) で終わる。
- 子の `run_all.py` には `AHC_UPDATE_GOLDEN` を渡さない (シェルに export してあっても、変異後の出力で `golden/` を上書きして通ってしまわないように)。
- `reg_` で始まる変異は、直したバグを入れ戻したもの。`full=True` の変異は sanitize ビルドでしか見えないので `--quick` を付けずに走る (遅い)。
- 時間がかかる変異 (メモリが暴走するもの) は `--timeout` を超えると `killed (timeout)` になる。

## 実行

```bash
python3 ahc/tests/run_all.py              # 全部
python3 ahc/tests/run_all.py --quick      # g++ のみ・軽量
python3 ahc/tests/run_all.py --timing     # 時間計測系のテストも
python3 ahc/tests/run_all.py -k bundle -v # id に bundle を含むものだけ (-k は複数可)
python3 ahc/tests/run_all.py -k CppUnits.test_sa -v   # C++ テスト 1 ファイル (cpp/test_sa.cpp) だけビルドして実行。-k cpp_units で C++ 全部
python3 ahc/tests/run_all.py --clean      # build/ を消して最初から
python3 ahc/tests/run_all.py --templates /path/to/copy   # 手を入れたコピーを検査 (AHC_TEMPLATES_DIR)
```

`-k` はテスト id (`test_cpp_units.CppUnits.test_sa` のような名前) への **大文字小文字を区別する部分一致**で、複数指定すると OR になる。
だから `-k test_sa` は `test_samples` にも当たる (1 ファイルだけなら `-k CppUnits.test_sa`)。何も選ばれなかったときは
「-k に一致するテストがない」を stderr に出して終了コード 2 で終わる (テスト失敗の 1 とは別。打ち間違いで緑にならない)。
選ばれるテストの確認は `--list`。

ビルド結果は `ahc/tests/build/` に内容ハッシュで残る (gitignore 済み)。2 回目以降は変更のあったものだけコンパイルされる。
キャッシュ鍵はコンパイラ・フラグ・ソース・`templates/` 全体・`check.hpp` に加えて、`include/` 全体と使う AtCoder Library (`atcoder/` 以下の全ファイル。stub なら stub) の内容。

## 必要なもの

- g++ (C++20)。clang++ と AtCoder Library は無くてもよい (clang++ が無ければ g++ だけ、ライブラリが無ければ空の stub を使う)。
- ライブラリの場所は `AC_LIBRARY`、無ければ `ac-library/`、`~/ac-library`、`~/kyopro/ac-library`、`/opt/ac-library` の順に探す。
- **メモリ上限**: テスト用バイナリ (`common.run()` で走らせるもの) には既定で 4096 MB の上限を掛ける。変異で確保が止まらなくなったときに、
  OOM killer の出番まで待たずに (ノート PC が固まる前に) 止めるため。`AHC_TEST_MEM_LIMIT_MB=8192` で変更、`0` で無効。
  通常ビルドは Linux で `sh -c 'ulimit -v ...; exec バイナリ'` 越しに実行して仮想メモリを制限する (他の OS では掛けない)。
  ASan は数 TB の仮想アドレス空間を予約するので、サニタイザ付きビルドには ulimit を掛けず、`ASAN_OPTIONS` に `hard_rss_limit_mb=N` を足して
  物理メモリだけを制限する (既にある `ASAN_OPTIONS` には追記し、利用者が `hard_rss_limit_mb` を指定していればそれを使う)。
  サニタイザ付きかどうかは `compile_cpp` がビルド時のフラグ (`-fsanitize*`) から記録する。足りないテストが出たら上限を上げる。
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
