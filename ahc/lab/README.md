# AHC Lab — 共通探索を実問題で検証する

問題ごとに初期解・解の表現・採点を実装し、共通の探索へ接続するC++17の実験環境。
HTTF本選の準備として、初見問題へ接続できる部品と、実測した限界を残す。

本番で使う入口は [HTTF準備ノート](../docs/05-httf-preparation.md)。
貼り付け用テンプレートは従来の [SA](../sa.cpp)、[beam](../beam.cpp)、
[chokudai](../chokudai.cpp)。このディレクトリは検証コードと実問題への適用例である。

## 最新の実験

[100位以内を目指した改善結果](docs/top100-results.md)と
[機械可読の最終集計](results/top100/summary.json)を参照。

- AHC028: 元の共通探索を固定し、デコーダにDPと前計算を追加。
- AHC042: 盤面を直接扱う汎用ビームと、問題固有の安全手・距離評価。
- AHC051: 平面DAG、確率の順伝播・逆伝播、最適割当。

前回の無作為3問実験とは別の改善段階。今回は開発用のローカル0000〜0029を使い、
コードを固定した後で元の本番入力を評価した。051の構成には公開解説を参照している。
初見の問題へ人間が制限時間内に同じ方針を実装できることを示す実験ではない。

## 実行する

```bash
cd ahc/lab
make top100
bin/ahc028-top100 --seconds 1.8 --seed 0 < data/ahc028/0000.txt > solution.txt
python3 -m tools.ahc028 --input data/ahc028/0000.txt --output solution.txt

# 提出可能な単一ファイルへ展開。出典URLコメントを含む。
python3 scripts/export_top100.py ahc028 --out submission.cpp
g++ -O3 -std=c++17 submission.cpp -o submission
```

`ahc042`・`ahc051`も同じエクスポータで展開できる。
ソルバーは標準入力から公式入力を読み、正式な解を標準出力へ出す。
診断は標準エラー。指定秒数は探索の目安であり、入出力・最終補完にも余裕を残す。

旧共通エンジンも利用できる。

```bash
make
bin/ahc-solve --problem ahc028 --method portfolio --seconds 1.8 --seed 0 \
  < data/ahc028/0000.txt > solution.txt
make test
```

共通エンジン対応は10問・11種類の表現。AHC074には別のオンライン方策を用意。
全74問の [カタログ](catalog/README.md)は調査資料であり、74問すべての解法実装ではない。

## 本選へ持ち帰る部品

| ファイル | 提供するもの | 問題ごとに必要な設計 |
| --- | --- | --- |
| `include/problem.hpp`, `include/search.hpp` | 型付き変数・順列の共通探索、温度推定、最良解保存 | 初期解、表現、採点、出力 |
| `include/beam_search.hpp` | ビーム幅制限、重複除去、履歴、完成経路の短縮 | 状態、合法手、中間評価、完成条件 |
| `include/assignment.hpp` | 最大重み完全割当、O(n³) | 割当対象と重み行列 |
| `adapters/ahc028_v2.hpp` | 外側の順序探索＋内側DPの具体例 | DPの状態と遷移、前計算できる範囲 |

共通エンジンはAHC番号を参照しない。問題固有の構築・DP・評価関数が解の質を左右する。
採点関数だけから解の表現や近傍を自動発見するソルバーではない。

## 入力・記録の範囲

このGitリポジトリにはコード、少数の開発入力、全最終スコアログ、凍結ソース、
公式採点照合、順位の集計を含める。大きな配布アーカイブ、全本番入力、全出力、
バイナリ、ダウンロードキャッシュは含めない。各入力のSHA-256はmanifestに残す。
旧実験の文書・PDFに記載した入力総数は、その実験環境の件数である。

本番入力と公式採点器を再生成するには、Python、Node.js、ネットワーク接続を使う。

```bash
python3 scripts/fetch_random_sources.py
node scripts/generate_original_cases.mjs
node scripts/generate_ahc051_system_all.mjs
```

028・042はALE-Benchの元の本番150入力、051は公式詳細順位データの全2000入力。
乱数seedは64bit整数の精度を失わないよう十進文字列で渡す。
公式ローカル入力を追加する場合は `scripts/fetch_inputs.py` を利用する。

### 再評価の例

CPU番号は `python3 -c 'import os; print(sorted(os.sched_getaffinity(0)))'` で確認し、
利用できる番号に置き換える。既存の実験ディレクトリを上書きしない名前を使う。

```bash
python3 scripts/benchmark_top100.py --problem ahc028 \
  --cpp specialized/ahc028.cpp --binary bin/ahc028-top100 \
  --input-dir data/original_contest/ahc028 --expected-cases 150 \
  --cpus 0 --out results/reproduce028 --method portfolio_dp
node scripts/verify_official_wasm.mjs results/reproduce028
```

時間で停止するため、実行機や負荷が変われば探索回数・得点も変わる。
本体と独立したPython検証器に加え、公式WebAssembly採点器でも出力を照合する。
実際のAtCoder提出・ジャッジ機でのAC確認は行っていない。

## 過去の実験と出典

- [初回の7問比較](docs/experiment-results.md)
- [未使用66問から抽選した3問の比較](docs/random-holdout-results.md)
- [028のDP分解](docs/top100-ahc028.md)
- [042の汎用ビーム](docs/top100-ahc042.md)
- [051の平面DAGと割当](docs/top100-ahc051.md)

公式問題・採点器・入力はAtCoder、028/042の本番入力・順位資料はAtCoder提供の
[ALE-Bench](https://huggingface.co/datasets/SakanaAI/ALE-Bench)を参照。
データと解説の権利は原著作者に属する。取得URLとハッシュはprovenanceに残す。

事前にAIで作成したコードを短期AHCで使う場合は、開始前の公開と提出コードへの
参照URLが必要。[公式ルール](https://info.atcoder.jp/entry/short-ahc-llm-rules-ja)と
各コンテストの案内に従う。エクスポータが付ける出典コメントを維持する。
