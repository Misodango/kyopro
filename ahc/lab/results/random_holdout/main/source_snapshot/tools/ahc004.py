"""Independent AHC004 checker and statement-distribution synthetic generator.

generate() uses Python RNG, so its seed is NOT the official Rust generator seed.
Official pregenerated inputs are in data/ahc004/ and should be preferred.
"""
from __future__ import annotations
import argparse
import json
import math
import random
from pathlib import Path


def generate(seed: int) -> str:
    rng = random.Random(seed)
    n = 20
    board = [[rng.choice("ABCDEFGH") for _ in range(n)] for _ in range(n)]
    average = rng.randint(4, 10)
    m = rng.randint(400, 800)
    words = []
    for _ in range(m):
        r, c, direction = rng.randrange(n), rng.randrange(n), rng.randrange(2)
        length = rng.randint(average - 2, average + 2)
        words.append("".join(board[(r + (k if direction else 0)) % n][(c + (0 if direction else k)) % n] for k in range(length)))
    return f"{n} {m}\n" + "\n".join(words) + "\n"


def check(input_text: str, output_text: str) -> dict:
    try:
        data = input_text.split()
        n, m = int(data[0]), int(data[1])
        words = data[2:]
        if len(words) != m:
            raise ValueError("input word count")
        rows = output_text.split()
        if len(rows) != n or any(len(row) != n for row in rows):
            raise ValueError("output must be exactly N rows of N characters")
        if any(c not in ".ABCDEFGH" for row in rows for c in row):
            raise ValueError("illegal output character")
        doubled = [row + row for row in rows]
        for c in range(n):
            column = "".join(rows[r][c] for r in range(n))
            doubled.append(column + column)
        matched = sum(any(word in line for line in doubled) for word in words)
        blanks = sum(row.count(".") for row in rows)
        raw = 1e8 * matched / m if matched < m else 1e8 * 2 * n * n / (2 * n * n - blanks)
        return {"valid": True, "score": math.floor(raw + 0.5), "matched": matched, "total": m, "blanks": blanks}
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
