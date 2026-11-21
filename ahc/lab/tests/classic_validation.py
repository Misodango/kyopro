"""Compare three independent Python output scorers with the C++ adapters.

Uses only seeds 0..4; no held-out benchmark scores are used for design.
"""
from __future__ import annotations
import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile


def main() -> None:
    root = Path(__file__).resolve().parents[1]
    checked = []
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        binary = tmp / "probe"
        subprocess.run(["g++", "-O2", "-std=c++17", str(root / "tests/classic_probe.cpp"), "-o", str(binary)], check=True)
        for contest in ("ahc004", "ahc006", "ahc012"):
            spec = importlib.util.spec_from_file_location(contest, root / "tools" / f"{contest}.py")
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
            for seed in range(5):
                infile = root / "data" / contest / f"{seed:04d}.txt"
                for mode in range(3):
                    outfile = tmp / "out.txt"
                    result = subprocess.check_output([str(binary), contest, str(infile), str(mode), str(seed), str(outfile)], text=True)
                    score, feasible = map(float, result.split())
                    independent = module.check(infile.read_text(), outfile.read_text())
                    assert feasible == 1 and independent["valid"], (contest, seed, mode, independent)
                    assert score == independent["score"], (contest, seed, mode, score, independent)
                    checked.append({"contest": contest, "seed": seed, "mode": mode, "score": int(score)})
            assert not module.check((root / "data" / contest / "0000.txt").read_text(), "")["valid"]
    report = {"passed": True, "score_agreements": len(checked), "seeds": "0..4", "modes": ["greedy", "random", "perturbed"], "checks": checked}
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
