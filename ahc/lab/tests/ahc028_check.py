"""Correctness-only AHC028 checks on predeclared development seeds 0000-0002."""
from __future__ import annotations
import hashlib
import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
HARNESS = r'''
#include "adapters/ahc028.hpp"
#include <fstream>
#include <iomanip>
int main(int argc,char** argv) {
    if(argc!=5)return 2;
    std::ifstream in(argv[1]);ahc::AHC028 problem(in);
    std::mt19937_64 rng(20261121);
    auto x=problem.initial(rng);int mode=std::stoi(argv[2]);
    if(mode==1)std::shuffle(x.begin(),x.end(),rng);
    if(mode==2)for(int i=0;i<10;++i)
        std::swap(x[ahc::randint(rng,0,x.size()-1)],x[ahc::randint(rng,0,x.size()-1)]);
    if(std::string(argv[3])=="invalid")x[1]=x[0];
    auto score=problem.evaluate(x);
    std::cout<<std::setprecision(17)<<score.score<<' '<<score.utility<<' '<<score.feasible<<'\n';
    if(score.feasible){std::ofstream out(argv[4]);problem.write_solution(x,out);}
}
'''


def main() -> None:
    spec = importlib.util.spec_from_file_location("checker", ROOT / "tools/ahc028.py")
    checker = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(checker)
    core_hashes = {str(path.relative_to(ROOT)): hashlib.sha256(path.read_bytes()).hexdigest()
                   for path in (ROOT / "include/problem.hpp", ROOT / "include/search.hpp")}
    records = []
    with tempfile.TemporaryDirectory() as folder:
        temp = Path(folder)
        source, binary, output = temp / "probe.cpp", temp / "probe", temp / "out.txt"
        source.write_text(HARNESS)
        subprocess.run(["g++", "-O2", "-std=c++17", "-I", str(ROOT), str(source), "-o", str(binary)], check=True)
        for seed in range(3):
            candidate = ROOT / "data/ahc028" / f"{seed:04d}.txt"
            infile = candidate if candidate.exists() else ROOT / "corpus-samples/ahc028" / f"{seed:04d}.txt"
            for mode in range(3):
                score, utility, feasible = map(float, subprocess.check_output(
                    [str(binary), str(infile), str(mode), "valid", str(output)], text=True).split())
                checked = checker.check(infile.read_text(), output.read_text())
                assert feasible and checked["valid"] and checked["covered"] == checked["total_words"] == 200
                assert score == checked["score"] and utility == -checked["cost"], (seed, mode, score, checked)
                assert checked["operations"] <= 1000
                records.append({"seed": seed, "mode": mode, **checked})
            invalid = subprocess.check_output([str(binary), str(infile), "0", "invalid", str(output)], text=True)
            assert invalid.split()[-1] == "0"
        toy = "2 2\n0 0\nAB\nCD\nAAAAA\nAAAAB\n"
        infile = temp / "toy.txt"
        infile.write_text(toy)
        score, utility, feasible = map(float, subprocess.check_output(
            [str(binary), str(infile), "0", "valid", str(output)], text=True).split())
        checked = checker.check(toy, output.read_text())
        assert feasible and score == 9993 and utility == -7
        assert checked["operations"] == 6 and checked["covered"] == 2
        assert checker.check(toy, "")["score"] == 500
        assert checker.check(toy, "0 0\n" * 5)["score"] == 1000
        assert not checker.check(toy, "0")["valid"]
        assert not checker.check(toy, "-1 0\n")["valid"]
        assert not checker.check(toy, "2 0\n")["valid"]
        assert not checker.check(toy, "0 0\n" * 5001)["valid"]
        clipped = checker.check(toy, "1 1\n0 0\n" * 2497 + "0 0\n" * 5 + "0 1\n")
        assert clipped["valid"] and clipped["operations"] == 5000 and clipped["score"] == 1001
    assert all(hashlib.sha256((ROOT / path).read_bytes()).hexdigest() == digest
               for path, digest in core_hashes.items())
    print(json.dumps({"passed": True, "official_development_seed_ids": [0, 1, 2],
                      "score_agreements": len(records), "checks": records,
                      "core_files_unchanged": core_hashes}, indent=2))


if __name__ == "__main__":
    main()
