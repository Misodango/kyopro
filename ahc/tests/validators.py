"""samples/ の例題 (巡回路・グリッド・目標を踏む) の入力生成と出力の検証。C++ とは独立した純 Python。

出典: https://github.com/Misodango/kyopro/blob/main/ahc/tests/validators.py

- parse_* は入力テキストを読む。check_* は出力が正しいかを assert で確かめ、評価値 (長さ・得点・手数) を返す。
- 予備解 (サンプルが文書化している最低ライン) を求める関数: identity_tour_length / grid_fallback_score /
  goal_greedy_moves。judge() は評価値と予備解を返し、worse() は予備解より悪いかを判定する。
- gen_* は random.Random(seed) から小さな入力を作る (同じ seed なら同じ入力)。
"""
from __future__ import annotations

import math
import random

KINDS = ('tour', 'grid', 'goal')


# ---------------------------------------------------------------- tour
def parse_tour(text: str) -> list[tuple[int, int]]:
    """入力 `N` と N 行の `x y` を点のリストにする。"""
    tok = text.split()
    n = int(tok[0])
    assert len(tok) == 1 + 2 * n, f'tour input: expected {1 + 2 * n} tokens, got {len(tok)}'
    return [(int(tok[1 + 2 * i]), int(tok[2 + 2 * i])) for i in range(n)]


def tour_length(pts, order) -> float:
    n = len(order)
    return sum(math.hypot(pts[order[i]][0] - pts[order[(i + 1) % n]][0],
                          pts[order[i]][1] - pts[order[(i + 1) % n]][1]) for i in range(n))


def check_tour(inp: str, out: str) -> float:
    """出力が 0..N-1 の順列 (空白区切りの 1 行) であることを確かめ、閉路の長さを返す。"""
    pts = parse_tour(inp)
    n = len(pts)
    assert out.endswith('\n') and out.count('\n') == 1, f'tour output must be exactly one line: {out!r}'
    tok = out.split()
    assert len(tok) == n, f'tour has {len(tok)} entries, expected {n}'
    order = [int(t) for t in tok]
    assert sorted(order) == list(range(n)), f'not a permutation of 0..{n - 1}: {order}'
    return tour_length(pts, order)


def identity_tour_length(inp: str) -> float:
    pts = parse_tour(inp)
    return tour_length(pts, list(range(len(pts))))


# ---------------------------------------------------------------- grid
def parse_grid(text: str):
    tok = text.split()
    h, w, t = int(tok[0]), int(tok[1]), int(tok[2])
    assert len(tok) == 3 + h * w, f'grid input: expected {3 + h * w} tokens, got {len(tok)}'
    return h, w, t, [int(x) for x in tok[3:]]


def check_grid(inp: str, out: str) -> int:
    """T 文字の UDLR で盤の外へ出ないことを確かめ、初めて踏んだマスの合計 (開始マス込み) を返す。"""
    h, w, t, pts = parse_grid(inp)
    assert out.endswith('\n') and out.count('\n') == 1, f'grid output must be exactly one line: {out!r}'
    moves = out[:-1]
    assert len(moves) == t, f'expected {t} moves, got {len(moves)}'
    r = c = 0
    seen = {0}
    score = pts[0]
    for i, ch in enumerate(moves):
        assert ch in 'UDLR', f'bad character {ch!r} at {i}'
        r += {'U': -1, 'D': 1}.get(ch, 0)
        c += {'L': -1, 'R': 1}.get(ch, 0)
        assert 0 <= r < h and 0 <= c < w, f'left the board at move {i}: ({r},{c})'
        if r * w + c not in seen:
            seen.add(r * w + c)
            score += pts[r * w + c]
    return score


def grid_fallback_score(inp: str) -> int:
    """サンプルの予備解 (マス 0 と、その右 (W == 1 なら下) のマスの往復) の得点。"""
    h, w, t, pts = parse_grid(inp)
    neighbour = 1 if w > 1 else w
    return pts[0] + (pts[neighbour] if t >= 1 else 0)


# ---------------------------------------------------------------- goal
def parse_goal(text: str):
    tok = text.split()
    h, w, k = int(tok[0]), int(tok[1]), int(tok[2])
    assert len(tok) == 3 + 2 * k, f'goal input: expected {3 + 2 * k} tokens, got {len(tok)}'
    return h, w, [(int(tok[3 + 2 * i]), int(tok[4 + 2 * i])) for i in range(k)]


def check_goal(inp: str, out: str) -> int:
    """UDLR の 1 行で、盤の外へ出ず、目標を全部踏み、最後の目標を踏んだ手で終わることを確かめ、手数を返す。"""
    h, w, targets = parse_goal(inp)
    assert out.endswith('\n') and out.count('\n') == 1, f'goal output must be exactly one line: {out!r}'
    moves = out[:-1]
    left = set(targets)
    if not left:
        assert moves == '', f'K = 0 needs an empty output, got {moves!r}'
        return 0
    r = c = 0
    for i, ch in enumerate(moves):
        assert ch in 'UDLR', f'bad character {ch!r} at {i}'
        r += {'U': -1, 'D': 1}.get(ch, 0)
        c += {'L': -1, 'R': 1}.get(ch, 0)
        assert 0 <= r < h and 0 <= c < w, f'left the board at move {i}: ({r},{c})'
        left.discard((r, c))
        assert left or i == len(moves) - 1, f'moves continue after the last target was visited (move {i})'
    assert not left, f'{len(left)} targets not visited'
    return len(moves)


def goal_greedy_moves(inp: str) -> int:
    """goal_problem.hpp の greedy() の再実装 (最寄りの未訪問の目標へ、縦、横の順に動く)。手数を返す。"""
    h, w, targets = parse_goal(inp)
    left = set(range(len(targets)))
    r = c = 0
    moves = 0
    while left:
        best, dist = -1, 1 << 30
        for i in sorted(left):  # 同点は番号の小さいほう
            d = abs(targets[i][0] - r) + abs(targets[i][1] - c)
            if d < dist:
                best, dist = i, d
        tr, tc = targets[best]
        while (r, c) != (tr, tc):
            if r != tr:
                r += -1 if r > tr else 1
            else:
                c += -1 if c > tc else 1
            moves += 1
            for i in [i for i in left if targets[i] == (r, c)]:
                left.discard(i)
    return moves


# ---------------------------------------------------------------- 共通
def judge(kind: str, inp: str, out: str):
    """出力を検証し、(評価値, 予備解の評価値) を返す。不正なら AssertionError。"""
    if kind == 'tour':
        return check_tour(inp, out), identity_tour_length(inp)
    if kind == 'grid':
        return check_grid(inp, out), grid_fallback_score(inp)
    if kind == 'goal':
        return check_goal(inp, out), goal_greedy_moves(inp)
    raise ValueError(kind)


def worse(kind: str, value, baseline) -> bool:
    """value が baseline より悪いか。tour と goal は小さいほど、grid は大きいほど良い。"""
    if kind == 'tour':
        return value > baseline + 1e-9 * max(1.0, abs(baseline))
    if kind == 'goal':
        return value > baseline
    return value < baseline


# ---------------------------------------------------------------- 生成
def fmt_tour(pts) -> str:
    return f'{len(pts)}\n' + ''.join(f'{x} {y}\n' for x, y in pts)


def fmt_grid(h, w, t, pts) -> str:
    return f'{h} {w} {t}\n' + ''.join(' '.join(map(str, pts[r * w:(r + 1) * w])) + '\n' for r in range(h))


def fmt_goal(h, w, targets) -> str:
    return f'{h} {w} {len(targets)}\n' + ''.join(f'{r} {c}\n' for r, c in targets)


def gen_tour(rng: random.Random, n: int, span: int = 1000) -> str:
    """span が小さいと重複する点が多くなる。"""
    return fmt_tour([(rng.randint(0, span), rng.randint(0, span)) for _ in range(n)])


def gen_grid(rng: random.Random, h: int, w: int, t: int, negative: bool = False) -> str:
    lo = -50 if negative else 0
    return fmt_grid(h, w, t, [rng.randint(lo, 99) for _ in range(h * w)])


def gen_goal(rng: random.Random, h: int, w: int, k: int) -> str:
    cells = rng.sample(range(1, h * w), k)
    return fmt_goal(h, w, [(c // w, c % w) for c in cells])
