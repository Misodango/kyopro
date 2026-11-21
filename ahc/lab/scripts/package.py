#!/usr/bin/env python3
"""Package reproducible source, official inputs, and completed results only."""
from pathlib import Path
import argparse
import hashlib
import json
import zipfile

ROOT=Path(__file__).resolve().parents[1]

def main():
    ap=argparse.ArgumentParser();ap.add_argument('--out',type=Path,default=ROOT.parent/'ahc_solver_lab.zip')
    a=ap.parse_args();summary_path=ROOT/'results/main/summary.json'
    summary=json.loads(summary_path.read_text())
    # Performance output is deliverable only after the paired validator succeeds.
    validation=summary.get('validation',{})
    if summary.get('status')!='ok' or validation.get('all_runs_paired') is not True or validation.get('errors') or validation.get('invalid_run_count',0):
        raise SystemExit('Refusing to package an invalid main benchmark')
    random_summary=ROOT/'results/random_holdout/summary.json'
    if (ROOT/'results/random_holdout/main/runs.jsonl').exists():
        if not random_summary.exists():raise SystemExit('Random holdout results are incomplete')
        random_result=json.loads(random_summary.read_text())
        rv=random_result.get('validation',{})
        if random_result.get('status')!='ok' or rv.get('invalid')!=0 or not rv.get('engine_unchanged') or rv.get('official_wasm_scoring_agreements')!=rv.get('runs'):
            raise SystemExit('Refusing to package an invalid random holdout experiment')
    manifest={};files=[]
    exclude={'.research','__pycache__','_build','bin','.git','tmp','pdf-draft'}
    for p in sorted(ROOT.rglob('*')):
        if not p.is_file() or any(x in exclude for x in p.relative_to(ROOT).parts):continue
        rel=p.relative_to(ROOT)
        if p.suffix in {'.pyc','.o','.so'}:continue
        if rel.parts[:2] in [('results','smoke'),('results','preflight')]:continue
        if rel.name.startswith('submission-smoke') or rel.name.startswith('milp-smoke'):continue
        if p.resolve()==a.out.resolve():continue
        files.append((p,rel));manifest[str(rel)]={'bytes':p.stat().st_size,'sha256':hashlib.sha256(p.read_bytes()).hexdigest()}
    a.out.parent.mkdir(parents=True,exist_ok=True)
    with zipfile.ZipFile(a.out,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=6) as z:
        for p,rel in files:z.write(p,Path('ahc-solver-lab')/rel)
        z.writestr('ahc-solver-lab/PACKAGE_MANIFEST.json',json.dumps(manifest,indent=2,ensure_ascii=False)+'\n')
    with zipfile.ZipFile(a.out) as z:
        if z.testzip() is not None:raise SystemExit('archive integrity check failed')
    print(json.dumps({'archive':str(a.out.resolve()),'files':len(files)+1,'bytes':a.out.stat().st_size,
                      'sha256':hashlib.sha256(a.out.read_bytes()).hexdigest()}))

if __name__=='__main__':main()
