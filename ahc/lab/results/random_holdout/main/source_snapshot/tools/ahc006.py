"""Independent AHC006 checker and statement-distribution synthetic generator.

generate() uses Python RNG, not the official ChaCha20 seed sequence.
"""
from __future__ import annotations
import argparse
import json
import math
import random
from pathlib import Path


def generate(seed: int) -> str:
    rng = random.Random(seed)
    orders = []
    while len(orders) < 1000:
        a, b, c, d = (rng.randint(0, 800) for _ in range(4))
        if abs(a - c) + abs(b - d) >= 100:
            orders.append(f"{a} {b} {c} {d}")
    return "\n".join(orders) + "\n"


def check(input_text: str, output_text: str) -> dict:
    try:
        data = list(map(int, input_text.split()))
        if len(data) != 4000:
            raise ValueError("input must contain 1000 orders")
        orders = [tuple(data[i:i + 4]) for i in range(0, 4000, 4)]
        tokens = list(map(int, output_text.split()))
        cursor, selected, path = 0, None, None
        while cursor < len(tokens):
            m = tokens[cursor]
            cursor += 1
            if m < 0 or cursor + m >= len(tokens):
                raise ValueError("invalid order count")
            selected = tokens[cursor:cursor + m]
            cursor += m
            n = tokens[cursor]
            cursor += 1
            if n < 0 or cursor + 2 * n > len(tokens):
                raise ValueError("invalid route length")
            path = [tuple(tokens[i:i + 2]) for i in range(cursor, cursor + 2 * n, 2)]
            cursor += 2 * n
        if selected is None or len(selected) != 50 or len(set(selected)) != 50:
            raise ValueError("must select exactly 50 distinct orders")
        if any(not 1 <= i <= 1000 for i in selected):
            raise ValueError("order ID outside 1..1000")
        if not path or path[0] != (400, 400) or path[-1] != (400, 400):
            raise ValueError("route must start and finish at depot")
        if any(not 0 <= v <= 800 for point in path for v in point):
            raise ValueError("route coordinate outside 0..800")
        first, last = {}, {}
        for index, point in enumerate(path):
            first.setdefault(point, index)
            last[point] = index
        for order_id in selected:
            a, b, c, d = orders[order_id - 1]
            if (a, b) not in first or (c, d) not in last or first[a, b] >= last[c, d]:
                raise ValueError(f"order {order_id} not delivered after pickup")
        length = sum(abs(x1 - x2) + abs(y1 - y2) for (x1, y1), (x2, y2) in zip(path, path[1:]))
        return {"valid": True, "score": math.floor(1e8 / (1000 + length) + 0.5), "distance": length, "selected": 50}
    except (ValueError, IndexError) as exc:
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
