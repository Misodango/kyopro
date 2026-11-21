# 何を共通化し、何を問題別に残すか

## 検証する仮説

最も実用的な仮説は「ルールベースで合法解を作る関数があり、その選択順・優先度・パラメータを外から変えられるなら、残りの探索は共通エンジンに渡せる」です。

任意の採点プログラムだけを読み取って、短時間で強い変数表現・近傍・差分計算を自動発明する、という仮説までは今回のコードは検証していません。

## 三つの契約

| 契約 | 渡すもの | 共通側ができること | 今回 |
| --- | --- | --- | --- |
| 型付きブラックボックス | 整数/カテゴリ/順列、合法性、採点、初期解 | 汎用変異、山登り、焼きなまし、探索操作選択 | C++本体 |
| 構築ルール付きブラックボックス | 上記に加え、優先順などから合法解を構築する関数 | 複雑な制約を構築側に任せ、順序や設定を探索 | AHC004 order、041、073など |
| 数理モデル | ソルバーが扱える変数・制約・目的式 | 伝播、緩和、分枝限定、境界・ギャップの計算 | AHC001有限候補MILP |

「どの解が良いか計算できる」ことと「ソルバーが制約の構造を読める」ことは違います。たとえば外部のC++関数 `score(x)` を呼べるだけでは、MILPの線形制約行列やCP-SATの整数制約にはなりません。公式のモデルAPIは下記参考資料にあります。

## 最小の問題別実装

```cpp
class MyProblem : public ahc::Problem {
 public:
  std::string name() const override;
  ahc::Schema schema() const override;
  ahc::Genome initial(std::mt19937_64&) const override;
  ahc::Evaluation evaluate(const ahc::Genome&) const override;
  void write_solution(const ahc::Genome&, std::ostream&) const override;
};
```

`evaluate()` に書くのは、採点と必要な復号です。ここへ焼きなまし・2-opt・大近傍探索などを隠して入れると、今回の「探索を共通化できたか」という比較では別条件になります。既存アダプターの初期化やデコーダに含まれる貪欲処理は各ドキュメントに明記しました。

### AHC004の比較が重要な理由

文字盤を直接変える場合、1文字変えても新しい単語が一つも完成しないことがあります。一方、単語を置く順番を変更し、その順番で同じ配置ルールを実行すれば、一回の変更が意味を持ちやすくなります。ただし後者は盤面全体の再構築が必要で、評価1回の計算量が増えます。

今回の二つのアダプターは初期盤面をバイト単位で一致させ、得点計算も同じ実装を共有します。比較している差は、初期解の強さではなく、探索空間と1回の評価コストです。「意味のある表現なら必ず勝つ」とは事前に仮定せず、同じ時間予算で測ります。

## 実装していない重要な機能

- 因子グラフなどからの自動差分評価。現在は候補を丸ごと採点します。
- 任意の非可行初期値からの制約充足。アダプターには可行初期解を要求します。
- 制約違反度を使った探索。現在は非可行候補を棄却します。
- 未見の問題を判断して最適なアルゴリズムを選ぶ学習済みモデル。
- オンライン問題の共通方策最適化。AHC074の因果的テスターを接続点として用意しました。
- 74問すべてのアダプター。

現状の適応型探索は、実行中の改善履歴から操作確率を調整する方式です。74問からメタ学習したソルバーではありません。`portfolio`の時間配分も共通の固定値です。

## 先行する考え方

問題別のデコーダと問題共通の探索を分離する考え方は、BRKGAなどの既存研究にあります。本実装はその考え方に近いインターフェースを用いていますが、BRKGAの忠実な再実装ではありません。今回検証した新しい点は、その契約をAHCの異なる過去問と短い時間制限へ適用したときの挙動です。

Nevergradはパラメータ表現とブラックボックス最適化を分離する実装例です。Timefoldのmove selectorは、変数の型から変更・交換などを構成する例になります。既存ソルバーの存在自体は、AHCで十分に強いことの証拠にはならないため、今回のローカル実験と分けて扱います。

## 参考資料（一次資料）

- Gonçalves and Resende, *Biased random-key genetic algorithms for combinatorial optimization*, Journal of Heuristics17,2011: <https://mauricio.resende.info/abstracts/srkga.html> / <https://mauricio.resende.info/doc/srkga.pdf>
- Nevergrad, Parametrizing your optimization: <https://facebookresearch.github.io/nevergrad/parametrization.html>
- Timefold Solver, Move Selector reference: <https://docs.timefold.ai/timefold-solver/latest/optimization-algorithms/move-selector-reference>
- OR-Tools, CP-SAT Solver: <https://developers.google.com/optimization/cp/cp_solver>
- SciPy, `scipy.optimize.milp`: <https://docs.scipy.org/doc/scipy/reference/generated/scipy.optimize.milp.html>
- 各AHCの公式問題文は [全74問カタログ](../catalog/README.md) に個別リンクを記載。
