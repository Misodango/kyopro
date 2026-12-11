#!/usr/bin/env bash
# 出典 https://github.com/Misodango/kyopro/blob/main/ahc/httf2027-final-ref/open.sh
# 本選で見るコードを、herdr の新しいタブに分割して開く。
#
#   ./open.sh                         ahc002 の自分の版と解答を左右に開く
#   ./open.sh A B C D                 好きなファイルを 1〜4 個。2 個は左右、3〜4 個は 2×2 に並べる
#   ./open.sh ../templates/beam.cpp ahc002_beam_mine.cpp    テンプレートも同じように開ける
#
# ファイル名は、今いるディレクトリからの相対パスか、このディレクトリの中の名前で書く。
# 見るコマンドは環境変数 VIEWER で変えられる（既定は bat、無ければ less）。例: VIEWER='nvim -R' ./open.sh ...
# OPEN_NO_FOCUS=1 を付けると、新しいタブへ移らない。
# 閉じるときは、各ペインで q を押してから、herdr でタブを閉じる。
# herdr の中（HERDR_ENV=1）で動かしていないときは、ファイルの一覧を出すだけ。
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)

if [ $# -eq 0 ]; then set -- ahc002_beam_mine.cpp ahc002_beam_answer.cpp; fi
if [ $# -gt 4 ]; then echo "open.sh: 一度に開けるのは 4 個まで" >&2; exit 2; fi
files=()
for f in "$@"; do
  if [ -f "$f" ]; then files+=("$(realpath "$f")")
  elif [ -f "$here/$f" ]; then files+=("$(realpath "$here/$f")")
  else echo "open.sh: $f が見つからない" >&2; exit 1
  fi
done

if [ "${HERDR_ENV:-}" != 1 ]; then
  echo "herdr の中ではないので、開かずに一覧だけ出す:"
  printf '  %s\n' "${files[@]}"
  exit 0
fi

if [ -z "${VIEWER:-}" ]; then
  if command -v bat >/dev/null; then VIEWER='bat --paging=always --style=header'
  else VIEWER='less'
  fi
fi

# herdr の返す JSON の result から 1 つ取り出す。例: get "['pane']['pane_id']"
get() { python3 -c "import json, sys; print(json.load(sys.stdin)['result']$1)"; }

focus=--focus
[ "${OPEN_NO_FOCUS:-}" = 1 ] && focus=--no-focus
tab_json=$(herdr tab create --workspace "$HERDR_WORKSPACE_ID" --cwd "$here" --label ref "$focus")
tab=$(get "['tab']['tab_id']" <<<"$tab_json")
panes=("$(get "['root_pane']['pane_id']" <<<"$tab_json")")
split() { herdr pane split "$1" --direction "$2" --cwd "$here" --no-focus | get "['pane']['pane_id']"; }
# 並べ方: 1 左上、2 右上、3 左下、4 右下
if [ ${#files[@]} -ge 2 ]; then panes+=("$(split "${panes[0]}" right)"); fi
if [ ${#files[@]} -ge 3 ]; then panes+=("$(split "${panes[0]}" down)"); fi
if [ ${#files[@]} -ge 4 ]; then panes+=("$(split "${panes[1]}" down)"); fi

for i in "${!files[@]}"; do
  p=${panes[$i]}
  # シェルのプロンプトが出てからコマンドを送る（出る前に送ると消えることがある）
  herdr pane wait-output "$p" --regex '\S' --source visible --timeout 5000 >/dev/null || true
  herdr pane rename "$p" "$(basename "${files[$i]}")" >/dev/null
  herdr pane run "$p" "$VIEWER $(printf '%q' "${files[$i]}")" >/dev/null
done
echo "開いたタブ: $tab（ペイン ${panes[*]}）"
