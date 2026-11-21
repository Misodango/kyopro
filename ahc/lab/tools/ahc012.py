"""Independent full-geometry AHC012 checker and synthetic generator.

The checker supports all legal line orientations even though the C++ search
adapter deliberately restricts its representation to axis-parallel cuts.
generate() is distribution-matched Python RNG, not official seed equivalence.
"""
from __future__ import annotations
import argparse
import collections
import json
import math
import random
from pathlib import Path


def generate(seed: int) -> str:
    rng = random.Random(seed)
    counts = [rng.randint(1, 100) for _ in range(10)]
    n = sum(d * a for d, a in enumerate(counts, 1))
    points, buckets = [], collections.defaultdict(list)
    while len(points) < n:
        x, y = rng.randint(-9999, 9999), rng.randint(-9999, 9999)
        if x * x + y * y >= 10**8:
            continue
        bx, by = x // 11, y // 11
        if any((x - px)**2 + (y - py)**2 <= 100 for dx in (-1, 0, 1) for dy in (-1, 0, 1) for px, py in buckets[bx + dx, by + dy]):
            continue
        points.append((x, y))
        buckets[bx, by].append((x, y))
    return f"{n} 100\n" + " ".join(map(str, counts)) + "\n" + "".join(f"{x} {y}\n" for x, y in points)


def check(input_text: str, output_text: str) -> dict:
    try:
        values = list(map(int, input_text.split()))
        n, maximum = values[:2]
        demand = values[2:12]
        if len(values) != 12 + n * 2:
            raise ValueError("invalid input point count")
        points = list(zip(values[12::2], values[13::2]))
        tokens = list(map(int, output_text.split()))
        cursor, lines = 0, None
        while cursor < len(tokens):
            count = tokens[cursor]
            cursor += 1
            if count < 0 or count > maximum or cursor + 4 * count > len(tokens):
                raise ValueError("invalid cut count")
            lines = [tuple(tokens[i:i + 4]) for i in range(cursor, cursor + 4 * count, 4)]
            cursor += 4 * count
            for px, py, qx, qy in lines:
                if (px, py) == (qx, qy) or any(abs(v) > 10**9 for v in (px, py, qx, qy)):
                    raise ValueError("invalid line endpoints")
        if lines is None:
            raise ValueError("empty output")
        pieces = collections.Counter()
        removed = 0
        for x, y in points:
            signature, on_cut = 0, False
            for index, (px, py, qx, qy) in enumerate(lines):
                side = (qx - px) * (y - py) - (qy - py) * (x - px)
                if side == 0:
                    on_cut = True
                    break
                if side > 0:
                    signature |= 1 << index
            if on_cut:
                removed += 1
            else:
                pieces[signature] += 1
        histogram = collections.Counter(pieces.values())
        served = sum(min(a, histogram[d]) for d, a in enumerate(demand, 1))
        score = math.floor(1e6 * served / sum(demand) + 0.5)
        return {"valid": True, "score": score, "served": served, "demand": sum(demand), "cuts": len(lines), "removed_points": removed}
    except (ValueError, IndexError, ZeroDivisionError) as exc:
        return {"valid": False, "score": 0, "error": str(exc)}


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--generate", type=int)
    p.add_argument("--input", type=Path)
    p.add_argument("--output", type=Path)
    args = p.parse_args()
    if args.generate is not None:
        print(generate(args.generate), end="")
    else:
        print(json.dumps(check(args.input.read_text(), args.output.read_text())))
