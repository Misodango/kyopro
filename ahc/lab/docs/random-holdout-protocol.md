# 未実装問題のランダム抽選と本番順位の比較

## 事前に固定したもの

前回実装した001・004・006・009・012・041・073・074を除いた66問題から、
Python `random.Random(20261121).sample(pool, 3)` で028・042・051を抽選した。
問題形式による除外や引き直しは行っていない。

共有 `include/search.hpp` と `include/problem.hpp` のハッシュを抽選時に保存。
新しい3アダプターは、公式問題文と公式ツールのみから、初期解と表現を1案ずつ作成した。
開発には各問題の公式入力0000〜0002だけを使用した。凍結後の得点調整は行っていない。
順位調査は解法担当とは分離し、参加者の解法・提出コードをソルバーに取り込んでいない。

共通設定は portfolio（山登り20%、焼きなまし60%、山登り20%）、seed0、
1.8秒のソフト予算、1worker。3問題とも公式制限は2秒。
最良手法を問題ごとに選び直す比較や、異なるseedの最良値採用はしていない。

## 評価データ

1. 主比較：028と042は公式配布0003〜0099の97件ずつ、051は公開済み本番2000ケースから
   seed20261121で一様に抽出した100件。各初期解・共通探索で588実行。
2. 本番入力の追加比較：調査中にAtCoder提供ALE-Benchの private seeds を発見した。
   原コンテストと同じ入力集合であることを論文Appendix A.2.2で確認したうえで、
   028・042の各150ケースを追加測定する。コードと実行ファイルは主比較から変更しない。
   各初期解・共通探索で600実行。主比較の結果も残す。

150ケース入力は現行の公式WebAssembly generatorから生成し、ALE-Bench同梱の別WASMでも
全150件を生成してバイト一致を確認した。64bit seedはJavaScript Numberに変換せず、
10進文字列のまま渡す。051の100ケースは入力メタデータN/M/Kも公式CSVと照合した。

すべての提出形式出力を、独立Pythonチェッカーと公式WebAssembly採点器で検証する。
計測終了時にはソース28ファイルと共有エンジンのハッシュを再照合する。

## 順位の意味

028・042は、元の本番150入力の得点合計を当時の全得点段階に照合した順位。
同点を圧縮したCSVなので、行数を参加人数として数えず、明示されたrankを使う。
本番入力であることと、CPU・実行環境まで本番と同じことは区別する。

051は、元の本番100ケースに限定した同条件の順位を主結果とする。
元の全2000ケースに対する順位は推定であり、固定係数β=1の補正により、
抽出ケースが全参加者にとって難しかった／易しかった影響を補正する。
参照集団は公式詳細CSVの1183行すべて、失敗ケースは相対0点。
同じケース列を自分と全参加者で再標本化する10000回のbootstrapを行う。
補正と区間の詳細は `random-ranking-review.md` と集計コードに記録する。

## 再現

入力と出力、順位データは同梱。通常の検証には再ダウンロードは不要。
公式採点器を再取得する場合のみ、次を実行する。

```bash
python3 scripts/fetch_random_sources.py
node scripts/generate_ahc051_system_sample.mjs
node scripts/generate_original_cases.mjs
```

初回の実験コマンドは以下。既存ログの上書きは拒否するため、新しい作業コピーか、
結果を退避したディレクトリで実行する。

```bash
make
python3 scripts/benchmark_random_holdout.py
node scripts/verify_official_wasm.mjs results/random_holdout/main
python3 scripts/benchmark_original_cases.py
node scripts/verify_official_wasm.mjs results/random_holdout/original150
python3 scripts/analyze_random_holdout.py
python3 scripts/build_random_report.py
```

## 出典・ライセンス

- [AtCoder提供 ALE-Bench データ](https://huggingface.co/datasets/SakanaAI/ALE-Bench)：
  Imajuku et al., Sakana AI / AtCoder, 2025。CC BY-ND 4.0。
  元のメタデータと順位CSVは無変更で同梱し、派生した分析・seed文字列とは区別する。
- [ALE-Bench 論文](https://arxiv.org/html/2506.09050v2)：Appendix A.2.2に原テスト集合との一致を説明。
- [AHC051公式詳細順位表](https://img.atcoder.jp/ahc_standings/index.html?contest=ahc051)：
  公開input.csvとresult.csv。失敗を含む元データから順位を再構成。
- 各問題の公式ページ、ツールURL、ハッシュは各アダプター文書とprovenanceに記録。
