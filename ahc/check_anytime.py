#!/usr/bin/env python3
"""Deadline regressions for compiled examples; independently replay their output."""
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parent


def run(name, **params):
    env = os.environ.copy()
    env.update({"P_" + key: str(value) for key, value in params.items()})
    p = subprocess.run([str(ROOT / "build" / name)], env=env,
                       text=True, capture_output=True, timeout=3)
    if p.returncode:
        raise AssertionError((name, params, p.returncode, p.stderr))
    return p.stdout


def grid_cells():
    # Independent reproduction of the example input, not of either search.
    x = 88172645463325252
    mask = (1 << 64) - 1
    result = []
    for _ in range(400):
        x ^= (x << 13) & mask
        x ^= x >> 7
        x ^= (x << 17) & mask
        result.append(1 + x % 99)
    return result


def replay(text):
    acts = text.strip()
    assert len(acts) == 100, ("incomplete action sequence", len(acts))
    cells = grid_cells()
    r = c = 0
    seen = {0}
    for action in acts:
        assert action in "RDLU", action
        dr, dc = {"R": (0, 1), "D": (1, 0), "L": (0, -1), "U": (-1, 0)}[action]
        r += dr
        c += dc
        assert 0 <= r < 20 and 0 <= c < 20, (r, c)
        seen.add(r * 20 + c)
    return sum(cells[p] for p in seen)


def main():
    checked = 0
    # Previously, TL <= initialization time made SA's progress denominator
    # nonpositive, potentially preventing termination altogether.
    for limit in [0, -1]:
        tour = list(map(int, run("sa", TL=limit).split()))
        assert sorted(tour) == list(range(200)), "invalid SA fallback"
        checked += 1
    for name in ["beam", "chokudai"]:
        baseline = replay(run(name, TL=0))
        checked += 1
        # Tiny positive search window used to return an unfinished prefix.
        limit = 21 if name == "beam" else 301
        assert replay(run(name, TL=limit)) >= baseline
        checked += 1
        if name == "beam":
            # A zero beam width must not index an empty frontier.
            assert replay(run(name, TL=100, WIDTH=0)) >= baseline
            checked += 1
    print(f"anytime regressions: {checked} passed")


if __name__ == "__main__":
    main()
