#!/usr/bin/env python3
"""Render the verified experiment summary as repository documentation."""
from pathlib import Path
import json

ROOT=Path(__file__).resolve().parents[1]
s=json.loads((ROOT/'results/top100/summary.json').read_text())
assert s['status']=='ok' and s['validation']['runs']==2300
p=s['problems'];a=p['ahc028'];b=p['ahc042'];c=p['ahc051']
maximum=max(v['max_process_seconds'] for v in p.values())
text=f'''# 100位以内を目指した改善実験

2026-11-21。前回のランダム3問を継続して改善した。
今回の目的は、HTTF本選で初見問題へ接続できる探索部品と設計例を用意すること。

## 結果

| 問題 | 前回の共通探索 | 今回 | 評価入力 |
| --- | ---: | ---: | --- |
| AHC028 | 250位相当 | **{a['historical_insertion_rank']}位相当** | 元の本番150件すべて |
| AHC042 | 497位相当 | **{b['historical_insertion_rank']}位相当** | 元の本番150件すべて |
| AHC051 | 約384位相当（100件からの推定） | **{c['historical_insertion_rank']}位相当** | 元の本番2000件すべて |

今回は3問とも全本番入力で得点を求め、当時の順位データへ照合した。
AtCoderへの提出ではなく、別の実行機で得た得点による順位相当である。
051の今回の順位は、前回と異なり100件からの推定ではない。

| 問題 | 今回の得点・品質 | 前回との比較 |
| --- | --- | --- |
| AHC028 | 合計{a['total_absolute_score']:,}点、平均コスト{a['mean_cost']:.2f} | 平均コスト2965.32から改善 |
| AHC042 | 合計{b['total_absolute_score']:,}点、平均{b['mean_operations']:.2f}手 | 平均240.70手から改善 |
| AHC051 | 相対点合計{c['total_relative_score']:,}、平均正分類率{100*c['correct_sorting_probability']:.2f}% | 同じ旧100件で比較した絶対スコアも改善 |

028・042は各150件の全ケースで前回のportfolioより改善した。
051は以前評価した同じ100件で、{c['previous_same100_comparison']['wins']}勝・
{c['previous_same100_comparison']['ties']}引き分け・{c['previous_same100_comparison']['losses']}敗。
過去100件と今回2000件では分布が違うため、全体平均同士をそのまま改善率にはしない。

## どこまで共通化できたか

### AHC028: 共通探索は変更なし

近い文字キーを選ぶ貪欲法を、単語内の最短路DPへ置き換えた。
開始位置・単語・重なりを前計算して、探索中は表を引く。
外側の単語順は前回と同じ`portfolio`、近傍・温度・時間配分もそのまま。
最後に固定した文字列全体のキー位置をDPで整える。

したがって、この問題では**問題側の復号方法を改善するだけで共通探索が100位以内へ届いた**。
持ち帰れる形は「外側の順序を探索し、内側の小さな選択は厳密に解く」。
DPの状態と遷移を見つける部分は、問題固有の設計として残る。

### AHC042: 共通ビームへ接続し直す

鬼を押し出して毎回戻す構成を外し、盤面を直接状態として持つ。
安全な一手と退出距離による中間評価を用意し、共通ビームへ渡す。
完成後は操作を削って全体を再生し、合法性と目標達成を保つ短縮だけ採用する。

`include/beam_search.hpp`に候補選別、重複除去、履歴、時間管理、操作削減を分離した。
盤面・合法手・距離評価は問題固有。元の順列portfolioだけを回した結果ではない。

### AHC051: 構造を広げ、部分問題を厳密に解く

固定二分木から、繰り返し分別・合流のできる平面DAGへ変更した。
Delaunay三角形分割で交差しない候補辺を作り、方向を付けて閉路を避ける。
流入確率と逆向きの正分類価値をDPで計算し、分別器・出口・搬入口を最適化する。
処理装置の種類は汎用Hungarian法で割り当てる。

この分解は[arr28氏の公式掲載解説](https://atcoder.jp/contests/ahc051/editorial/13660)
を参照し、コードは独立に実装した。今回の方式には問題専用の最適化が含まれる。
初見の問題を共通ソルバーが自動で解いたという意味ではない。

## 実験条件

- 元の抽選は未実装66問から3問、seed20261121。今回も同じ3問を継続。
- 開発は公式ローカル入力0000〜0029。開発案の比較を許容した改善段階。
- 各ソルバーを固定した後に元の本番入力を評価。最終評価の点を見た再調整なし。
- 予算1.8秒、各ソルバー1スレッド、seed0。公式制限は全問2秒。
- 028はCPU8、042はCPU3で各1worker。051はCPU4〜7の4workerで処理量を増やした。
  各入力のソルバーは1スレッドで、個別の予算は同じ1.8秒。
- g++14.2.0、C++17、`-O3`。探索時間で停止するため機種・負荷で得点は変わる。

## 検証

- **2300/2300出力が独立Python検証器で合法。**
- **2300/2300出力が未改変の公式WebAssembly採点器と一致。**
- 042の全150件で鬼残数0、福損失0。
- 親プロセスで測った実行時間は全件2秒以内、最大{maximum:.6f}秒。
  この計測には起動・入出力回収・親側の待ち時間も含む。
- 凍結したソース・バイナリに変更なし。再コンパイルした3バイナリもSHA-256が一致。
- 入力IDとSHA-256はmanifest、実行ログ、実ファイルで一致。
- 前回の051サンプル100件と今回2000件は、同じID・seedで入力ハッシュが全件一致。
- 単一ファイル展開版を3問ともコンパイルし、短い時間予算で合法出力を確認。

051の相対点は各ケースの最小絶対点を基準に整数のhalf-upで計算し、失敗は0点にする。
今回の出力が過去のケース最小値を更新した件数は{c['new_case_minima']}件。
更新がある場合は全参加者の正規化も更新し、厳密に高得点の人数＋1を順位とする。

## 本選準備としての読み方

100位以内の過去問解法が{sum(v['below100'] for v in p.values())}つできたことと、本選の初見問題で同じ設計を自力で
実装できることは別の測定である。HTTF本選は選抜された56名の大会なので、
過去AHCの順位から本選順位を直接予測しない。

優先する練習は、合法な初期解を出す、探索変数を決める、小さなDPや割当へ
分解する、同じケースで改善を確認する、の一連の手順。
[本選準備ノート](../../docs/05-httf-preparation.md)と
[時間切れでも完成解を返す修正](../../docs/06-anytime-fixes.md)に手順をまとめた。

## 記録と再現

- [集計JSON](../results/top100/summary.json)
- [ビルド一致確認](../results/top100/build_verification.json)
- `results/top100/final028/`、`final042/`、`final051/`:
  manifest、全実行ログ、公式採点照合、凍結ソース。
- `scripts/benchmark_top100.py`: ソース固定、CPU割当、実行、独立採点。
- `scripts/verify_official_wasm.mjs`: 公式採点器で全出力を再採点。
- `scripts/analyze_top100.py`: 入力・合法性・採点・時間の検証後に順位を計算。
- `scripts/export_top100.py`: 出典URL付き単一ファイルの生成。

全入力・出力の大きなファイル群はGitリポジトリの外に保存。
公式入力の取得・生成手順と再実行のコマンドは[README](../README.md)を参照。
元の028/042本番入力の同一性は[ALE-Bench論文Appendix A.2.2](https://arxiv.org/html/2506.09050v2#A2.SS2)、
051のケース・点数は[公式詳細順位](https://img.atcoder.jp/ahc_standings/index.html?contest=ahc051)に基づく。
'''
(ROOT/'docs/top100-results.md').write_text(text)
print('Wrote docs/top100-results.md from the verified 2300-run summary.')
