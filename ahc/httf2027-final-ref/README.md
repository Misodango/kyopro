# httf2027-final-ref

HACK TO THE FUTURE 2027 本選 (2026-12-12) の最中に見るための、練習で書いたコードの写し。
どれも 1 ファイルで、名前は `問題_解き方_誰が書いたか.cpp`。`mine` は本人が書いたもの、`answer` は AI が書いた解答。

## 開き方

herdr の中で次を打つと、新しいタブにファイルを並べて開く (2 個は左右、3〜4 個は 2×2)。

```bash
cd ~/kyopro/ahc/httf2027-final-ref
./open.sh                                          # ahc002 の自分の版と解答を左右に
./open.sh mining_sa_mine.cpp mining_sa_answer.cpp  # 好きなファイルを 4 個まで
./open.sh ../templates/sa.cpp ahc010_sa_answer.cpp # テンプレートも開ける
VIEWER='nvim -R' ./open.sh ahc046_beam_mine.cpp    # bat 以外で見る
```

各ペインは bat (無ければ less) で開く。`/` で検索、`q` で閉じる。行番号は less の中で `-N` と打つと出る。
herdr の外で動かすと、開かずにファイルの一覧だけを出す。

## 本人が書いたコード

2026-12-11 22:17 に、各問題の `a/` から写した。元のファイルとバイト単位で同じ。
中に貼ってあるテンプレートには、1 行目に `// 出典 ...` の URL がそのまま残っている。

| ファイル | 問題と解き方 | 元のファイル (書いた日時) |
|---|---|---|
| `ahc002_beam_mine.cpp` | AHC002 Walking on Tiles。ビームサーチ (beam.cpp) | `ahc002/a/main.cpp` (12-11 21:50) |
| `mining_sa_mine.cpp` | HTTF 2021 本選 A マイニング。焼きなまし (sa.cpp) | `future-contest-2021-final/a/main.cpp` (12-11 10:56) |
| `mining_beam_mine.cpp` | 同じ問題のビームサーチ版 (beam.cpp) | `future-contest-2021-final/a/1916_main.cpp` (12-09 19:16) |
| `ahc046_beam_mine.cpp` | AHC046。ビームサーチ (beam.cpp) | `ahc046/a/main.cpp` (12-08 18:18) |
| `httf2023final_interactive_mine.cpp` | HTTF 2023 本選。インタラクティブ (探索なし) | `future-contest-2023-final/a/main.cpp` (12-06 17:36) |
| `ahc042_beam_mine.cpp` | AHC042。ビームサーチ | `ahc042/a/main.cpp` (12-05 18:12) |
| `ahc012_sa_mine.cpp` | AHC012。焼きなまし | `ahc012/a/main.cpp` (12-03 16:19) |
| `ahc053_sa_mine.cpp` | AHC053。焼きなまし | `ahc053/a/main.cpp` (12-01 16:48) |

## AI が書いた解答

コンテスト前に AI が書いたコードなので、本選で使うときは、提出するコードの使った所に各ファイルの 1 行目の URL を書く。

| ファイル | 中身 | 提出に書く URL |
|---|---|---|
| `ahc002_beam_answer.cpp` | AHC002 のビームサーチ。今いるマスごとに盤面を 2 個までに絞る (`EndpointDiversity<2>`) | https://github.com/Misodango/kyopro/blob/main/ahc/httf2027-final-ref/ahc002_beam_answer.cpp |
| `ahc010_sa_answer.cpp` | AHC010 Loop Lines の焼きなまし (`anneal` にラムダを渡す型) | https://github.com/Misodango/kyopro/blob/main/ahc/httf2027-final-ref/ahc010_sa_answer.cpp |
| `mining_sa_answer.cpp` | マイニングの焼きなまし。掘る順番の末尾に Dijkstra で探した道を足す | https://github.com/Misodango/kyopro/blob/main/ahc/httf2027-final-ref/mining_sa_answer.cpp |

この 3 つは `#include "beam.cpp"` などでテンプレートを読む。手元で動かすときと、提出用に 1 ファイルにするときは次のとおり。

```bash
g++ -std=c++20 -O2 -I ../templates ahc010_sa_answer.cpp && ./a.out < ~/kyopro/ahc010/a/test/sample-1.in
python3 ../templates/scripts/bundle.py --acc ~/kyopro/acc/cpp/main.cpp -I ../templates ahc010_sa_answer.cpp -o main.cpp
```

## テンプレート

焼きなまし・ビームサーチ・chokudai サーチのテンプレートは [../templates/](../templates/) にある (`sa.cpp`、`beam.cpp`、`chokudai.cpp`、例は `samples/`)。
どのファイルも 1 行目に、提出に書く URL がある。
