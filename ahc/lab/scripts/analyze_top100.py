#!/usr/bin/env python3
"""Validate frozen all-original-input runs and calculate historical insertion ranks."""
import csv
import datetime
import hashlib
import json
import os
from pathlib import Path
import sys

os.environ.setdefault('OPENBLAS_NUM_THREADS', '1')
os.environ.setdefault('OMP_NUM_THREADS', '1')
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'results/top100'
OLD = ROOT / 'results/random_holdout'


def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def load(problem):
    folder = OUT / ('final' + problem[-3:])
    manifest = json.loads((folder / 'manifest.json').read_text())
    rows = [json.loads(s) for s in (folder / 'runs.jsonl').read_text().splitlines()]
    audit = json.loads((folder / 'source_audit.json').read_text())
    official = json.loads((folder / 'official_wasm_validation.json').read_text())
    expected = {v['case']: v['sha256'] for v in manifest['inputs'][problem]}
    got = {v['case']: v['input_sha256'] for v in rows}
    n = 2000 if problem == 'ahc051' else 150
    assert len(rows) == len(got) == len(expected) == n == manifest['expected_runs']
    assert got == expected, 'Input set changed or incomplete'
    assert not audit['changed_sources'] and audit['binary_unchanged']
    assert audit['runs'] == n and audit['invalid'] == 0
    assert official['runs'] == n and official['errors'] == 0
    assert sha(folder / 'source_snapshot/scripts/benchmark_top100.py') == manifest['script_sha256']
    official_cases = {(v['problem'], v['case'], v['method']): v for v in official['checks']}
    assert len(official_cases) == n
    for row in rows:
        v = official_cases[(row['problem'], row['case'], row['method'])]
        assert v['agrees'] and v['official_score'] == row['score'] == v['recorded_score']
    builds = json.loads((OUT / 'build_verification.json').read_text())
    build = next(v for v in builds['builds'] if v['problem'] == problem)
    assert build['identical'] and build['recorded_binary_sha256'] == manifest['binary_sha256'] == build['rebuilt_binary_sha256']
    assert all(v['valid'] and v['returncode'] == 0 for v in rows)
    assert all(v['local_process_within_official_limit'] for v in rows), 'At least one local process exceeded the official limit'
    for rel, h in manifest['source_sha256'].items():
        assert sha(ROOT / rel) == h, 'Frozen source changed'
    for v in rows:
        assert sha(ROOT / v['input_path']) == v['input_sha256']
    rows.sort(key=lambda v: int(v['case']))
    return rows, manifest


def metrics(rows):
    data = {
        'cases': len(rows), 'total_absolute_score': sum(v['score'] for v in rows),
        'mean_absolute_score': float(np.mean([v['score'] for v in rows])),
        'mean_process_seconds': float(np.mean([v['process_wall_seconds'] for v in rows])),
        'max_process_seconds': max(v['process_wall_seconds'] for v in rows),
    }
    for key in ['cost', 'operations', 'remaining_oni', 'removed_fuku', 'mean_correct_probability', 'installed_sorters']:
        vals = [v['checker'][key] for v in rows if key in v['checker']]
        if len(vals) == len(rows):
            data['mean_' + key] = float(np.mean(vals))
    return data


def rank_absolute(problem, score):
    prefix = 'ahc028-ale-bench' if problem == 'ahc028' else 'ahc042-ale'
    with (OLD / f'standings/{prefix}-standings_scores.csv').open() as f:
        curve = [(int(v['rank']), int(v['score'])) for v in csv.DictReader(f)]
    rank = next(r for r, s in curve if s <= score)
    threshold = next(s for r, s in curve if r == 99)
    return {'historical_insertion_rank': rank, 'rank99_score': threshold,
            'score_margin_to_rank99': score-threshold}


def relative_scores(raw, minimum):
    valid = raw >= 0
    denom = np.where(valid, raw, 1)
    return np.where(valid, (2 * 1_000_000_000 * minimum + denom) // (2 * denom), 0)


def main():
    problems = sys.argv[1:] or ['ahc028', 'ahc042', 'ahc051']
    result = {'created_utc': datetime.datetime.now(datetime.timezone.utc).isoformat(),
              'status': 'ok', 'scope': problems, 'problems': {}, 'validation': {'runs': 0, 'invalid': 0, 'official_matches': 0}}
    previous = json.loads((OLD / 'summary.json').read_text())
    old_rows = [json.loads(s) for s in (OLD / 'original150/runs.jsonl').read_text().splitlines()]
    for p in problems:
        rows, meta = load(p)
        data = metrics(rows)
        data.update(workers=meta['workers'], worker_cpu_affinity=meta['worker_cpu_affinity'], budget_seconds=meta['seconds'])
        if p != 'ahc051':
            data.update(rank_absolute(p, data['total_absolute_score']))
            old = {v['case']: v for v in old_rows if v['problem'] == p and v['method'] == 'portfolio'}
            data['previous_same_cases'] = previous['original_contest'][p]['portfolio']
            assert len(old) == len(rows)
            deltas = [v['score']-old[v['case']]['score'] for v in rows]
            data['paired_improvement'] = {'wins': sum(d > 0 for d in deltas), 'ties': sum(d == 0 for d in deltas), 'losses': sum(d < 0 for d in deltas)}
        else:
            with (OLD / 'standings/ahc051-result.csv').open() as f:
                reader = csv.reader(f); header = next(reader); raw_rows = list(reader)
            assert header[:2] == ['min', '1000000000']
            raw = np.asarray([[int(x) for x in v[1:]] for v in raw_rows], dtype=np.int64)
            assert raw.shape == (1183, 2000)
            with (OLD / 'standings/ahc051-input.csv').open() as f:
                input_rows = list(csv.DictReader(f))
            by_case = {v['case']: v for v in rows}
            assert set(by_case) == {v['file'] for v in input_rows}
            ours = np.asarray([by_case[v['file']]['score'] for v in input_rows], dtype=np.int64)
            assert np.all(ours > 0), 'Zero score requires special relative-score handling'
            old_min = np.min(np.where(raw >= 0, raw, np.iinfo(np.int64).max), axis=0)
            assert np.all(old_min > 0)
            new_min = np.minimum(old_min, ours)
            reference = relative_scores(raw, new_min[None, :])
            points = relative_scores(ours, new_min)
            total = int(points.sum()); totals = reference.sum(axis=1)
            old_totals = relative_scores(raw, old_min[None, :]).sum(axis=1)
            data.update(historical_insertion_rank=1+int(np.sum(totals > total)),
                        total_relative_score=total, historical_reference_rows=len(raw),
                        historical_positive_score_entrants=int(np.sum(old_totals > 0)),
                        new_case_minima=int(np.sum(ours < old_min)),
                        relative_normalization='Recomputed with min(historical case minimum, new score); exact rational half-up rounding',
                        correct_sorting_probability=1-float(ours.mean())/1e9,
                        rank99_historical_relative_score=int(np.sort(old_totals)[::-1][98]),
                        previous_full_rank_was_an_estimate=previous['ahc051_system_sample']['portfolio']['projected_full_rank'])
            plan = json.loads((OLD / 'system_sample.json').read_text())
            selected = [int(v['index']) for v in plan['cases']]
            old_cases = [json.loads(s) for s in (OLD / 'main/runs.jsonl').read_text().splitlines()]
            old_cases = {v['case']: v for v in old_cases if v['problem'] == p and v['method'] == 'portfolio'}
            assert len(old_cases) == 100
            delta = [old_cases[k]['score']-by_case[k]['score'] for k in old_cases]
            data['previous_same100_comparison'] = {
                'previous_mean_absolute_score': float(np.mean([v['score'] for v in old_cases.values()])),
                'new_mean_absolute_score': float(ours[selected].mean()),
                'wins': sum(d > 0 for d in delta), 'ties': sum(d == 0 for d in delta), 'losses': sum(d < 0 for d in delta),
            }
        data['below100'] = data['historical_insertion_rank'] < 100
        result['problems'][p] = data
        result['validation']['runs'] += len(rows)
        result['validation']['official_matches'] += len(rows)
    name = 'summary.json' if len(problems) == 3 else 'summary-'+'-'.join(problems)+'.json'
    (OUT / name).write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
