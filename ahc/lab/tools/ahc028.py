"""Independent official-format AHC028 output checker; no decoder assumptions."""
from __future__ import annotations
import argparse
import json
import math
from pathlib import Path
import random
import string


def generate(seed: int) -> str:
    """Distribution-matched fallback, not official ChaCha20 seed equivalence."""
    rng = random.Random(seed)
    n, m = 15, 200
    sr, sc = rng.randrange(n), rng.randrange(n)
    while True:
        letters = "".join(rng.choices(string.ascii_uppercase, k=n*n))
        if len(set(letters)) == 26:
            break
    words = set()
    while len(words) < m:
        words.add("".join(rng.choices(string.ascii_uppercase, k=5)))
    rows = [letters[r*n:(r+1)*n] for r in range(n)]
    return f"{n} {m}\n{sr} {sc}\n" + "\n".join(rows + sorted(words)) + "\n"


def validate_and_score(input_text: str, output_text: str) -> dict:
    try:
        tokens = input_text.split()
        n, m, sr, sc = map(int, tokens[:4])
        rows, words = tokens[4:4+n], tokens[4+n:]
        if len(rows) != n or any(len(row) != n for row in rows) or len(words) != m:
            raise ValueError("invalid input size")
        coordinates = list(map(int, output_text.split()))
        if len(coordinates) % 2:
            raise ValueError("output contains an incomplete coordinate pair")
        if len(coordinates) > 10000:
            raise ValueError("more than 5000 operations")
        total, typed = 0, []
        for r, c in zip(coordinates[::2], coordinates[1::2]):
            if not 0 <= r < n or not 0 <= c < n:
                raise ValueError("keyboard coordinate outside valid range")
            total += abs(r - sr) + abs(c - sc) + 1
            typed.append(rows[r][c])
            sr, sc = r, c
        text = "".join(typed)
        covered = sum(word in text for word in words)
        score = max(10000-total, 1001) if covered == m else math.floor(1000*(covered+1)/m + 0.5)
        return {"valid": True, "score": score, "cost": total, "covered": covered,
                "total_words": m, "operations": len(typed)}
    except (ValueError, IndexError, ZeroDivisionError) as exc:
        return {"valid": False, "score": 0, "error": str(exc)}


check = validate_and_score


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--generate", type=int)
    parser.add_argument("--input", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if args.generate is not None:
        print(generate(args.generate), end="")
    else:
        print(json.dumps(check(args.input.read_text(), args.output.read_text())))
