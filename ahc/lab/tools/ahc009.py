"""AHC009 exact backward-DP scorer and distribution-matched synthetic generator.

Synthetic Python seeds do not reproduce the official ChaCha20 inputs.
"""
from __future__ import annotations
import argparse
import json
import math
from pathlib import Path
import random


def generate(seed: int) -> str:
    rng = random.Random(seed)
    sr, sc, tr, tc = rng.randrange(5), rng.randrange(5), rng.randrange(15, 20), rng.randrange(15, 20)
    p = rng.randint(10, 50) / 100
    edges = [(r * 20 + c, r * 20 + c + 1) for r in range(20) for c in range(19)]
    edges += [(r * 20 + c, (r + 1) * 20 + c) for r in range(19) for c in range(20)]
    chosen = set()
    for _ in range(2):
        parent = list(range(400))
        def find(x):
            while parent[x] != x:
                parent[x] = parent[parent[x]]
                x = parent[x]
            return x
        ordered = edges.copy()
        rng.shuffle(ordered)
        for u, v in ordered:
            a, b = find(u), find(v)
            if a != b:
                parent[a] = b
                chosen.add((u, v))
    h = ["".join("0" if (r * 20 + c, r * 20 + c + 1) in chosen else "1" for c in range(19)) for r in range(20)]
    v = ["".join("0" if (r * 20 + c, (r + 1) * 20 + c) in chosen else "1" for c in range(20)) for r in range(19)]
    return f"{sr} {sc} {tr} {tc} {p:.2f}\n" + "\n".join(h + v) + "\n"


def check(input_text: str, output_text: str) -> dict:
    try:
        tokens = input_text.split()
        sr, sc, tr, tc = map(int, tokens[:4])
        p = float(tokens[4])
        h, v = tokens[5:25], tokens[25:44]
        if len(h) != 20 or len(v) != 19 or any(len(s) != 19 for s in h) or any(len(s) != 20 for s in v):
            raise ValueError("invalid wall data")
        text = output_text.strip()
        if len(text) > 200 or any(c not in "UDLR" for c in text):
            raise ValueError("output must be at most 200 U/D/L/R commands")
        transitions = {}
        for command in "UDLR":
            destinations = []
            for r in range(20):
                for c in range(20):
                    rr, cc = r, c
                    if command == "U" and r > 0 and v[r - 1][c] == "0": rr -= 1
                    if command == "D" and r < 19 and v[r][c] == "0": rr += 1
                    if command == "L" and c > 0 and h[r][c - 1] == "0": cc -= 1
                    if command == "R" and c < 19 and h[r][c] == "0": cc += 1
                    destinations.append(rr * 20 + cc)
            transitions[command] = destinations
        target = tr * 20 + tc
        value = [0.0] * 400
        success = [0.0] * 400
        # Backward value DP is independent of the forward probability-mass C++ evaluator.
        for index in range(len(text) - 1, -1, -1):
            next_value = [0.0] * 400
            next_success = [0.0] * 400
            reward = 400 - index
            for cell, destination in enumerate(transitions[text[index]]):
                if cell == target:
                    continue
                next_value[cell] = p * value[cell] + (1 - p) * (reward if destination == target else value[destination])
                next_success[cell] = p * success[cell] + (1 - p) * (1 if destination == target else success[destination])
            value, success = next_value, next_success
        expected = value[sr * 20 + sc]
        return {"valid": True, "score": math.floor(250000 * expected + 0.5), "expected_reward": expected, "success_probability": success[sr * 20 + sc], "length": len(text)}
    except (ValueError, IndexError) as exc:
        return {"valid": False, "score": 0, "error": str(exc)}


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
