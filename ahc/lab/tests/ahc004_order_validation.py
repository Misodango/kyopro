"""Test initial-board identity, independent scores, and decoder runtime."""
from __future__ import annotations
import hashlib
import importlib.util
import json
from pathlib import Path
import statistics
import subprocess
import tempfile

# Captured before refactoring the original raw-board greedy implementation.
ORIGINAL_INITIAL_SHA256 = [
    "ea114dc3e85798514339ae2879732e2b83be6aa4fc40917e0a97ab7e50987374",
    "09a1b0200c1d174e23e2be9e497ff0e5c39cdd7eb05d16783ac941817aec778a",
    "3a4061b793332adc12ef8e70ddabd2ffdd4ce3f18a5891b26f0860dfa664ba46",
    "d1050dcf1c1c433451e0387f4adfd0a16a0dcd530069b880eec18f923eec7209",
    "3558d43e247b4cfbc0cc2fb12a494a30c6772bc173ba16bc1e4f7cb7ea0b8064",
]


def main() -> None:
    root = Path(__file__).resolve().parents[1]
    spec = importlib.util.spec_from_file_location("checker", root / "tools/ahc004.py")
    checker = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(checker)
    checks = []
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        binary = tmp / "probe"
        subprocess.run(["g++", "-O2", "-std=c++17", str(root / "tests/ahc004_order_probe.cpp"), "-o", str(binary)], check=True)
        for seed in range(5):
            infile = root / "data/ahc004" / f"{seed:04d}.txt"
            for mode in range(3):
                outfile = tmp / "output.txt"
                score, valid, per_eval = map(float, subprocess.check_output([str(binary), str(infile), str(mode), "10", str(outfile)], text=True).split())
                independent = checker.check(infile.read_text(), outfile.read_text())
                assert valid and independent["valid"] and score == independent["score"], (seed, mode, score, independent)
                if mode == 0:
                    assert hashlib.sha256(outfile.read_bytes()).hexdigest() == ORIGINAL_INITIAL_SHA256[seed]
                checks.append({"seed": seed, "mode": mode, "score": int(score), "seconds_per_evaluation": per_eval})
    print(json.dumps({"passed": True, "score_agreements": len(checks), "initial_boards_byte_identical": 5, "median_seconds_per_evaluation": statistics.median(c["seconds_per_evaluation"] for c in checks), "checks": checks}, indent=2))


if __name__ == "__main__":
    main()
