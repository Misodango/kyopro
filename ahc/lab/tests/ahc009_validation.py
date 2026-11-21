"""Differential forward/backward probability-DP checks for AHC009."""
from __future__ import annotations
import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile
import time


def main() -> None:
    root = Path(__file__).resolve().parents[1]
    spec = importlib.util.spec_from_file_location("checker", root / "tools/ahc009.py")
    checker = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(checker)
    checks = []
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        binary = tmp / "probe"
        subprocess.run(["g++", "-O2", "-std=c++17", str(root / "tests/classic_probe.cpp"), "-o", str(binary)], check=True)
        for seed in range(5):
            infile = root / "data/ahc009" / f"{seed:04d}.txt"
            for mode in range(3):
                outfile = tmp / "out.txt"
                started = time.perf_counter()
                score, feasible = map(float, subprocess.check_output([str(binary), "ahc009", str(infile), str(mode), str(seed), str(outfile)], text=True).split())
                elapsed = time.perf_counter() - started
                checked = checker.check(infile.read_text(), outfile.read_text())
                assert feasible == 1 and checked["valid"] and score == checked["score"], (seed, mode, score, checked)
                checks.append({"seed": seed, "mode": mode, "score": int(score), "process_seconds": elapsed, "success_probability": checked["success_probability"]})
        open_grid = "0 0 0 1 0.25\n" + "\n".join(["0" * 19] * 20 + ["0" * 20] * 19) + "\n"
        one = checker.check(open_grid, "R")
        two = checker.check(open_grid, "RR")
        assert one["score"] == 75000000
        assert abs(two["expected_reward"] - (0.75 * 400 + 0.25 * 0.75 * 399)) < 1e-10
        assert not checker.check(open_grid, "R" * 201)["valid"]
        assert not checker.check(open_grid, "X")["valid"]
    print(json.dumps({"passed": True, "score_agreements": len(checks), "checks": checks}, indent=2))


if __name__ == "__main__":
    main()
