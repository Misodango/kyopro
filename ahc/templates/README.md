# ahc/templates

HTTF本選 (2026-12-12) で使う版の貼り付けテンプレート。上の階層の `sa.cpp`・`beam.cpp`・`chokudai.cpp` をもとに書き直したもので、使い方が違う (名前空間つき、`main` なし)。上の階層の `check.sh` は元の版を確かめるもので、このフォルダは対象外。

acc で作った main.cpp の `// clang-format on` より下に、ファイルを丸ごと貼る。1 行目の `// 出典 https://github.com/Misodango/kyopro/...` は消さずに一緒に貼る (コンテスト前に AI で用意したコードは出典を書く必要がある)。使い方は各ファイル冒頭のコメントに書いてある。

使い方の説明は [20261211-beam-sa-manual.html](20261211-beam-sa-manual.html) にまとめてある (どちらを使うか、貼り方、評価値と真の得点の分け方、時間、コンパイルエラー、困ったときの一覧)。

| ファイル | 内容 | 例 |
|---|---|---|
| `sa.cpp` | 焼きなまし (`ahc_sa`)。`anneal`、`search_forward`、`search_reversible`、`accept`、`tuned` | `samples/sa_tour.cpp`、`sa_tour_forward.cpp`、`sa_sequence.cpp` |
| `beam.cpp` | ビームサーチ (`ahc_beam`)。`search<Move, double>`、`try_widths`、Zobrist hash | `samples/beam_grid.cpp`、`beam_goal.cpp`、`beam_ahc002.cpp`、`beam_ahc002_penalty.cpp`、`beam_ahc002_trace.cpp`、`beam_skeleton.cpp` |
| `chokudai.cpp` | chokudai サーチ (`ahc_chokudai`)。保存した盤面の量から終了処理の時間を見込んで早めに止める (見込みは `sizeof(State)` × 保存数で、`std::vector` などが State の外に持つヒープ分は数えない。State がヒープを持つなら `node_cap` / `P_NODES` を下げるか、State のデータを固定長で State の中に持たせる。期限を越えうる)。残した盤面は `release_memory()` で解放できる | `samples/chokudai_grid.cpp` |
| `arg_index.hpp` | 条件を満たす候補から評価値が最小・最大の番号を選ぶ | |
| `contest_start.hpp` | 時計を起動して入出力を設定する | |
| `route_moves.hpp` | 経路に集荷と配達を順に挿すときの最小の増分を求める | |

`samples/beam_then_climb.cpp` は、ビームの答えを焼きなましのテンプレートで山登りする例 (2 つのテンプレートを 1 ファイルに貼る)。

```bash
cd ahc/templates/samples
g++ -std=c++20 -O2 beam_grid.cpp && ./a.out < inputs/grid.txt
P_WIDTH=2000 ./a.out < inputs/grid.txt   # 環境変数 P_<名前> で param(...) の値を変える
```

- 評価値の型は `search<Move, double>` のように必ず書く（省略するとコンパイルエラー）。`try_widths` の型引数は省略でき、`run` の戻り値から決まる（`try_widths<Move, double>` と書いてもよい）。
- chokudai の `P_NODES` を 100 万以上にするときは、一度提出して時間を確かめる。終了処理の見込み (0.45 ms/MB) は手元の PC で決めた値。
