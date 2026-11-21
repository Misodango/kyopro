#!/usr/bin/env python3
"""Freeze a submission and evaluate original contest cases on assigned CPU cores.

Each solver is single-threaded. Parallel workers are throughput only; elapsed
time, CPU allocation, full source/input hashes, and all outputs are retained.
"""
import argparse
import concurrent.futures
import datetime
import hashlib
import importlib
import json
import os
from pathlib import Path
import platform
import queue
import shlex
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))


def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--problem', required=True, choices=['ahc028', 'ahc042', 'ahc051'])
    ap.add_argument('--cpp', type=Path, required=True)
    ap.add_argument('--binary', type=Path, required=True)
    ap.add_argument('--input-dir', type=Path, required=True)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--method', default='enhanced')
    ap.add_argument('--seconds', type=float, default=1.8)
    ap.add_argument('--seed', type=int, default=0)
    ap.add_argument('--cpus', nargs='+', type=int, required=True)
    ap.add_argument('--expected-cases', type=int, required=True)
    ap.add_argument('--extra-args', default='')
    a = ap.parse_args()
    a.cpp = a.cpp.resolve(); a.binary = a.binary.resolve()
    a.input_dir = a.input_dir.resolve(); a.out = a.out.resolve()
    if a.out.exists() and any(a.out.iterdir()):
        raise SystemExit('Refusing to overwrite a completed or partial evaluation.')
    if not a.binary.is_file():
        raise SystemExit('Compile the requested solver binary before evaluation.')
    if len(set(a.cpus)) != len(a.cpus) or not set(a.cpus) <= os.sched_getaffinity(0):
        raise SystemExit('Requested CPUs are unavailable or duplicated.')
    inputs = sorted(a.input_dir.glob('*.txt'))
    if len(inputs) != a.expected_cases:
        raise SystemExit(f'Expected {a.expected_cases} inputs, found {len(inputs)}')
    deps = subprocess.check_output(['g++', '-std=c++17', '-MM', str(a.cpp)], text=True, cwd=ROOT)
    paths = [Path(x).resolve() for x in shlex.split(deps.replace('\\\n', ' ').split(':', 1)[1])]
    checker_path = ROOT / 'tools' / (a.problem + '.py')
    paths += [checker_path]
    paths = sorted(set(paths))
    sources = {str(p.relative_to(ROOT)): sha(p) for p in paths}
    a.out.mkdir(parents=True, exist_ok=True)
    for p in paths:
        copy = a.out / 'source_snapshot' / p.relative_to(ROOT)
        copy.parent.mkdir(parents=True, exist_ok=True)
        copy.write_bytes(p.read_bytes())
    script_hash = sha(Path(__file__))
    script_copy = a.out / 'source_snapshot/scripts/benchmark_top100.py'
    script_copy.parent.mkdir(parents=True, exist_ok=True)
    script_copy.write_bytes(Path(__file__).read_bytes())
    manifest = {
        'created_utc': datetime.datetime.now(datetime.timezone.utc).isoformat(),
        'purpose': 'Frozen solver evaluated against all original contest inputs; no tuning on these results.',
        'problem': a.problem, 'problems': [a.problem], 'method': a.method,
        'seconds': a.seconds, 'official_limit_seconds': 2.0, 'solver_seed': a.seed,
        'workers': len(a.cpus), 'worker_cpu_affinity': a.cpus, 'single_threaded_solver': True,
        'expected_runs': len(inputs), 'binary_sha256': sha(a.binary),
        'source_sha256': sources, 'script_sha256': script_hash,
        'compiler_version': subprocess.check_output(['g++', '--version'], text=True).splitlines()[0],
        'python': sys.version, 'platform': platform.platform(),
        'command': sys.argv, 'extra_solver_args': shlex.split(a.extra_args),
        'inputs': {a.problem: [{'case': p.stem, 'path': str(p.relative_to(ROOT)), 'sha256': sha(p)} for p in inputs]},
    }
    (a.out / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    mod = importlib.import_module('tools.' + a.problem)
    check = getattr(mod, 'check', None) or mod.validate_and_score
    ready = queue.Queue()

    def worker(cpu, assigned):
        try:
            for p in assigned:
                dest = a.out / 'outputs' / a.problem / a.method / (p.stem + '-r' + str(a.seed) + '.txt')
                dest.parent.mkdir(parents=True, exist_ok=True)
                cmd = ['taskset', '-c', str(cpu), str(a.binary), '--seconds', str(a.seconds), '--seed', str(a.seed)]
                cmd += shlex.split(a.extra_args)
                row = {'problem': a.problem, 'case': p.stem, 'method': a.method,
                       'solver_seed': a.seed, 'input_path': str(p.relative_to(ROOT)),
                       'input_sha256': sha(p), 'cpu': cpu, 'budget_seconds': a.seconds,
                       'official_limit_seconds': 2.0, 'output_path': str(dest.relative_to(a.out))}
                text = p.read_text(); start = time.perf_counter()
                try:
                    r = subprocess.run(cmd, input=text, text=True, capture_output=True, timeout=10)
                    elapsed = time.perf_counter() - start
                    dest.write_text(r.stdout)
                    row.update(process_wall_seconds=elapsed, returncode=r.returncode,
                               local_process_within_official_limit=elapsed <= 2.0,
                               stderr=r.stderr[-6000:])
                    result = check(text, r.stdout)
                    row.update(checker=result, score=result.get('score', 0), valid=bool(r.returncode == 0 and result.get('valid')))
                    if a.problem == 'ahc042':
                        row['complete'] = bool(result.get('solved'))
                except Exception as e:
                    row.update(valid=False, score=0, error=repr(e), process_wall_seconds=time.perf_counter()-start)
                    row['local_process_within_official_limit'] = False
                ready.put(row)
        finally:
            ready.put(None)

    count = invalid = overtime = ended = 0
    with (a.out / 'runs.jsonl').open('w') as log, concurrent.futures.ThreadPoolExecutor(max_workers=len(a.cpus)) as pool:
        futures = [pool.submit(worker, cpu, inputs[i::len(a.cpus)]) for i, cpu in enumerate(a.cpus)]
        while ended < len(a.cpus):
            row = ready.get()
            if row is None:
                ended += 1
                continue
            log.write(json.dumps(row) + '\n'); log.flush()
            count += 1; invalid += not row['valid']; overtime += not row['local_process_within_official_limit']
            if not row['valid']:
                print('INVALID', json.dumps(row), flush=True)
            if count % 25 == 0 or count == len(inputs):
                print(f'{a.problem}: {count}/{len(inputs)}; invalid={invalid}; over2s={overtime}', flush=True)
        for f in futures:
            f.result()
    changed = [s for s, h in sources.items() if sha(ROOT / s) != h]
    audit = {'runs': count, 'invalid': invalid, 'over_official_local_time': overtime,
             'changed_sources': changed, 'binary_unchanged': sha(a.binary) == manifest['binary_sha256'],
             'benchmark_script_unchanged': sha(Path(__file__)) == script_hash,
             'completed_utc': datetime.datetime.now(datetime.timezone.utc).isoformat()}
    (a.out / 'source_audit.json').write_text(json.dumps(audit, indent=2) + '\n')
    print(json.dumps(audit), flush=True)
    return bool(invalid or overtime or changed or count != len(inputs)
                or not audit['binary_unchanged'] or not audit['benchmark_script_unchanged'])


if __name__ == '__main__':
    raise SystemExit(main())
