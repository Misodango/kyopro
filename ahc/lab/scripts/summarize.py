#!/usr/bin/env python3
"""Summarize paired AHC runs without mixing raw scores across problems.

The resampling unit is an input case, after averaging solver seeds within that
case. Invalid, duplicate, incomplete, or unpaired runs fail closed. NumPy is
required; Matplotlib is required unless --no-plot is specified.
"""
from __future__ import annotations
import argparse
import csv
from datetime import datetime, timezone
import hashlib
import json
import math
from pathlib import Path
import re
import sys

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
METHOD_ORDER = ['baseline', 'hc', 'sa', 'adaptive', 'portfolio']
LABELS = {'baseline':'Initial', 'hc':'Hill climb', 'sa':'Annealing',
          'adaptive':'Adaptive', 'portfolio':'Portfolio'}
COLORS = {'hc':'#397DB5', 'sa':'#D28730', 'adaptive':'#8B63A8',
          'portfolio':'#16877D', 'baseline':'#606A75'}
TITLES = {'ahc001':'Rectangles', 'ahc004':'Letter grid',
          'ahc004_order':'Word order / decoder ablation', 'ahc006':'Delivery',
          'ahc009':'Noisy route', 'ahc012':'Cake cuts', 'ahc041':'Forest',
          'ahc073':'Teleports'}


def order_methods(methods):
    return [m for m in METHOD_ORDER if m in methods] + sorted(set(methods)-set(METHOD_ORDER))


def base_problem(problem):
    match = re.match(r'ahc\d{3}', problem)
    return match.group() if match else problem


def close(a, b):
    return math.isclose(float(a), float(b), rel_tol=1e-12, abs_tol=1e-9)


def numeric(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value)


def command_option(command, option, multiple=False):
    try:
        start = command.index(option)+1
    except ValueError:
        return None
    if not multiple:
        return command[start] if start < len(command) else None
    end = start
    while end < len(command) and not str(command[end]).startswith('--'):
        end += 1
    return command[start:end]


def expected_design(manifest):
    """Use explicit design fields, with old benchmark-command compatibility."""
    command = manifest.get('command', [])
    design = {}
    for name in ['problems', 'methods', 'solver_seeds']:
        value = manifest.get(name)
        if value is None:
            value = command_option(command, '--'+name.replace('_','-'), multiple=True)
        if value is not None:
            design[name] = [int(v) for v in value] if name=='solver_seeds' else list(value)
    for name in ['cases', 'start', 'expected_runs']:
        value = manifest.get(name)
        if value is None:
            value = command_option(command, '--'+name.replace('_','-'))
        if value is not None:
            design[name] = int(value)
    return design


def read_and_validate(run_dir):
    runs_file = run_dir/'runs.jsonl'
    raw = runs_file.read_bytes()
    manifest_path = run_dir/'manifest.json'
    manifest = json.loads(manifest_path.read_text()) if manifest_path.exists() else {}
    rows, errors, bad, duplicates = [], [], [], []
    by_key = {}
    for line_number, line in enumerate(raw.decode('utf-8').splitlines(), 1):
        if not line.strip():
            continue
        try:
            row = json.loads(line)
            key = (row['problem'], str(row['case']), row['method'], int(row['solver_seed']))
            row['case'], row['solver_seed'] = key[1], key[3]
            if key in by_key:
                duplicates.append({'line':line_number, 'key':list(key)})
            by_key[key] = row
            row_errors = []
            if row.get('valid') is not True:
                row_errors.append('run marked invalid')
            if row.get('returncode', 0) != 0:
                row_errors.append('nonzero solver exit')
            if row.get('checker', {}).get('valid') is not True:
                row_errors.append('independent checker did not validate output')
            if row.get('score_agrees') is not True:
                row_errors.append('internal/independent scores did not agree')
            if not numeric(row.get('score')):
                row_errors.append('score is not finite')
            if numeric(row.get('score')) and not close(row['score'], row.get('checker', {}).get('score', math.nan)):
                row_errors.append('independent score mismatch')
            for field in ['elapsed', 'process_wall_seconds', 'budget_seconds']:
                if not numeric(row.get(field)) or row[field] < 0:
                    row_errors.append(f'{field} missing or invalid')
            if row.get('score_direction', 'max') not in ['max', 'min']:
                row_errors.append('unknown score direction')
            if row_errors:
                bad.append({'line':line_number, 'key':list(key), 'reasons':row_errors,
                            'solver_error':row.get('error')})
            rows.append(row)
        except (ValueError, TypeError, KeyError) as exc:
            errors.append(f'line {line_number}: {exc}')
    if not rows:
        errors.append('no complete runs')
    if bad:
        errors.append(f'{len(bad)} invalid run(s); no performance means will be calculated')
    if duplicates:
        errors.append(f'{len(duplicates)} duplicate run key(s)')
    design = expected_design(manifest)
    problems = sorted({r['problem'] for r in rows})
    if 'expected_runs' in design and len(rows) != design['expected_runs']:
        errors.append(f"incomplete run count: expected {design['expected_runs']}, found {len(rows)}")
    if 'problems' in design and set(problems) != set(design['problems']):
        errors.append('observed problem set differs from manifest')
    grouped = {}
    for problem in problems:
        group = [r for r in rows if r['problem']==problem]
        cases = sorted({r['case'] for r in group})
        methods = order_methods({r['method'] for r in group})
        seeds = sorted({r['solver_seed'] for r in group})
        if 'baseline' not in methods:
            errors.append(f'{problem}: baseline missing')
        if 'cases' in design and len(cases) != design['cases']:
            errors.append(f"{problem}: expected {design['cases']} cases, found {len(cases)}")
        if 'cases' in design and 'start' in design:
            available = sorted((ROOT/'data'/base_problem(problem)).glob('*.txt'))
            if available:
                planned = [p.stem for p in available[design['start']:design['start']+design['cases']]]
                if cases != planned:
                    errors.append(f'{problem}: input case labels differ from manifest start/cases')
        if 'methods' in design and set(methods) != set(design['methods']):
            errors.append(f'{problem}: method set differs from manifest')
        if 'solver_seeds' in design and set(seeds) != set(design['solver_seeds']):
            errors.append(f'{problem}: solver seed set differs from manifest')
        directions = {r.get('score_direction', 'max') for r in group}
        if len(directions) != 1:
            errors.append(f'{problem}: score directions differ')
        for case in cases:
            fingerprints = {r.get('input_sha256') for r in group if r['case']==case}
            if len(fingerprints) != 1 or None in fingerprints:
                errors.append(f'{problem}/{case}: input fingerprints differ or missing')
            for seed in seeds:
                matched = [by_key.get((problem, case, m, seed)) for m in methods]
                if any(r is None for r in matched):
                    errors.append(f'{problem}/{case}/seed{seed}: unpaired methods')
                    continue
                budgets = {(r.get('budget_seconds'), r.get('budget_iterations',0)) for r in matched}
                if len(budgets) != 1:
                    errors.append(f'{problem}/{case}/seed{seed}: methods have different budgets')
                baseline = by_key.get((problem, case, 'baseline', seed))
                if baseline and numeric(baseline.get('score')):
                    for row in matched:
                        if not numeric(row.get('initial_score')) or not close(row['initial_score'], baseline['score']):
                            errors.append(f"{problem}/{case}/seed{seed}/{row['method']}: different initial score")
        grouped[problem] = {'rows':group,'cases':cases,'methods':methods,'seeds':seeds,
                            'direction':next(iter(directions), 'max')}
    ablation = {'present':False}
    if 'ahc004' in grouped and 'ahc004_order' in grouped:
        ablation = {'present':True, 'base':'ahc004', 'variant':'ahc004_order',
                    'same_input_and_initial_score':True, 'same_initial_output':True,
                    'checked_baseline_pairs':0}
        left, right = grouped['ahc004'], grouped['ahc004_order']
        if left['cases'] != right['cases'] or left['seeds'] != right['seeds'] or left['methods'] != right['methods']:
            errors.append('AHC004 ablation: case/seed/method sets differ')
        for case in left['cases']:
            for seed in left['seeds']:
                a = by_key.get(('ahc004',case,'baseline',seed))
                b = by_key.get(('ahc004_order',case,'baseline',seed))
                if not a or not b:
                    errors.append('AHC004 ablation: missing baseline pair');continue
                if a.get('input_sha256') != b.get('input_sha256') or not close(a.get('score',math.nan),b.get('score',math.nan)):
                    ablation['same_input_and_initial_score']=False
                    errors.append(f'AHC004 ablation/{case}/seed{seed}: input/initial score differs')
                if a.get('output_path') and b.get('output_path'):
                    try:
                        same=(run_dir/a['output_path']).read_text().split()==(run_dir/b['output_path']).read_text().split()
                    except OSError as exc:
                        errors.append(f'AHC004 ablation initial-output check: {exc}');same=False
                    if not same:
                        ablation['same_initial_output']=False
                        errors.append(f'AHC004 ablation/{case}/seed{seed}: initial board differs')
                else:
                    ablation['same_initial_output']=None
                ablation['checked_baseline_pairs']+=1
    validation={'run_count':len(rows),'invalid_run_count':len(bad),'invalid_runs':bad,
                'duplicate_count':len(duplicates),'duplicates':duplicates,
                'errors':list(dict.fromkeys(errors)),'expected_design':design,
                'all_runs_paired':not errors,'ablation':ablation}
    return rows, grouped, manifest, validation, hashlib.sha256(raw).hexdigest()


def bootstrap_indices(problem, n, count, seed):
    digest=int.from_bytes(hashlib.sha256(problem.encode()).digest()[:8],'little')
    rng=np.random.default_rng((seed+digest)%(2**64))
    return rng.integers(0,n,size=(count,n))


def comparison(scores, reference, boot_scores, boot_reference, direction, confidence):
    mean=float(scores.mean()); ref_mean=float(reference.mean())
    multiplier=1 if direction=='max' else -1
    differences=multiplier*(scores-reference)
    ties=np.isclose(scores,reference,rtol=1e-12,atol=1e-9)
    q=[(1-confidence)/2,1-(1-confidence)/2]
    delta_ci=np.quantile(multiplier*(boot_scores-boot_reference),q).tolist()
    result={'mean_score_difference':mean-ref_mean,
            'mean_direction_adjusted_difference':multiplier*(mean-ref_mean),
            'direction_adjusted_difference_ci':delta_ci,
            'wins':int(np.sum((differences>0)&~ties)),
            'ties':int(np.sum(ties)),
            'losses':int(np.sum((differences<0)&~ties)),
            'ratio_of_means':None,'gain_percent':None,'gain_percent_ci':None}
    if ref_mean>0 and np.all(boot_reference>0):
        result.update(ratio_of_means=mean/ref_mean,
                      gain_percent=100*multiplier*(mean/ref_mean-1),
                      gain_percent_ci=np.quantile(100*multiplier*(boot_scores/boot_reference-1),q).tolist())
    else:
        result['ratio_undefined_reason']='Reference mean is nonpositive in the sample or at least one bootstrap replicate.'
    return result


def timing_stats(rows, official_limit, absolute_tolerance, relative_tolerance):
    elapsed=[r['elapsed'] for r in rows]; wall=[r['process_wall_seconds'] for r in rows]
    timed=[r for r in rows if not r.get('budget_iterations',0)]
    excess=lambda r,key: max(0.,r[key]-r['budget_seconds'])
    tolerance=lambda r:max(absolute_tolerance,relative_tolerance*r['budget_seconds'])
    return {'mean_solver_elapsed_seconds':float(np.mean(elapsed)),
            'max_solver_elapsed_seconds':max(elapsed),
            'mean_process_wall_seconds':float(np.mean(wall)),
            'max_process_wall_seconds':max(wall),
            'wall_time_budget_run_count':len(timed),
            'solver_budget_overrun_count':sum(excess(r,'elapsed')>0 for r in timed),
            'solver_budget_material_overrun_count':sum(excess(r,'elapsed')>tolerance(r) for r in timed),
            'max_solver_budget_overrun_seconds':max([excess(r,'elapsed') for r in timed],default=0.),
            'process_budget_overrun_count':sum(excess(r,'process_wall_seconds')>0 for r in timed),
            'process_budget_material_overrun_count':sum(excess(r,'process_wall_seconds')>tolerance(r) for r in timed),
            'max_process_budget_overrun_seconds':max([excess(r,'process_wall_seconds') for r in timed],default=0.),
            'official_time_limit_seconds':official_limit,
            'process_wall_above_official_limit_count':None if official_limit is None else sum(v>official_limit for v in wall)}


def build_summary(grouped, manifest, validation, args, source_hash):
    limits={}
    catalog=ROOT/'catalog/catalog.json'
    if catalog.exists():
        limits={r['contest_id']:r.get('time_limit_seconds') for r in json.loads(catalog.read_text())['contests']}
    summary={'schema_version':1,'status':'ok','created_utc':datetime.now(timezone.utc).isoformat(),
             'run_directory':str(args.run),'runs_sha256':source_hash,
             'validation':validation,'representation_count':len(grouped),
             'unique_contest_count':len({base_problem(p) for p in grouped}),
             'workers':manifest.get('workers'),
             'bootstrap':{'unit':'input case; solver seeds averaged within case first',
                          'replicates':args.bootstrap_samples,'confidence':args.confidence,'seed':args.seed,
                          'interval':'paired percentile, pointwise, no multiple-comparison correction',
                          'gain':'100 * direction * (mean(method) / mean(reference) - 1)',
                          'direction':'max: +1; min: -1'},
             'timing':{'material_overrun_tolerance_seconds':args.overrun_tolerance_ms/1000,
                       'material_overrun_tolerance_fraction':args.overrun_tolerance_fraction,
                       'rule':'Material overrun is excess above max(absolute tolerance, budget * fraction); strict overruns are also reported.'},
             'warnings':[], 'problems':{}}
    if manifest.get('workers')!=1:
        summary['warnings'].append('Workers != 1 or unknown: process contention may affect wall-time comparisons.')
    if any(len(g['cases'])<10 for g in grouped.values()):
        summary['warnings'].append('Some groups contain fewer than 10 input cases; bootstrap intervals are exploratory.')
    case_arrays={}; boot_arrays={}
    for problem,group in grouped.items():
        cases,methods,seeds=group['cases'],group['methods'],group['seeds']
        lookup={(r['case'],r['method'],r['solver_seed']):r for r in group['rows']}
        scores={m:np.array([np.mean([lookup[c,m,s]['score'] for s in seeds]) for c in cases],dtype=float) for m in methods}
        indices=bootstrap_indices(problem,len(cases),args.bootstrap_samples,args.seed)
        boot={m:scores[m][indices].mean(axis=1) for m in methods}
        case_arrays[problem]=scores;boot_arrays[problem]=boot
        result={'contest_id':base_problem(problem),'is_representation_ablation':problem!=base_problem(problem),
                'score_direction':group['direction'],'case_count':len(cases),'cases':cases,
                'solver_seed_count':len(seeds),'solver_seeds':seeds,'methods':{}}
        for method in methods:
            rows=[r for r in group['rows'] if r['method']==method]
            q=[(1-args.confidence)/2,1-(1-args.confidence)/2]
            stats={'run_count':len(rows),'invalid_count':0,'mean_score':float(scores[method].mean()),
                   'mean_score_ci':np.quantile(boot[method],q).tolist(),
                   'mean_initial_score':float(np.mean([r['initial_score'] for r in rows])),
                   'mean_evaluations':float(np.mean([r.get('evaluations',math.nan) for r in rows])),
                   'case_mean_scores':dict(zip(cases,scores[method].tolist())),
                   'comparisons':{}}
            stats.update(timing_stats(rows,limits.get(base_problem(problem)),args.overrun_tolerance_ms/1000,args.overrun_tolerance_fraction))
            for reference in ['baseline','hc','sa']:
                if reference in methods:
                    stats['comparisons'][reference]=comparison(scores[method],scores[reference],boot[method],boot[reference],group['direction'],args.confidence)
            result['methods'][method]=stats
        summary['problems'][problem]=result
    if validation['ablation']['present']:
        left,right='ahc004','ahc004_order'
        n=len(grouped[left]['cases'])
        indices=bootstrap_indices('ahc004-representation-ablation',n,args.bootstrap_samples,args.seed)
        ablation={'base_representation':left,'variant_representation':right,
                  'same_initial_board_assertion':validation['ablation'],
                  'interpretation':'Paired representation comparison on the same problem, not an independent eighth contest.',
                  'methods':{}}
        for method in grouped[left]['methods']:
            a,b=case_arrays[left][method],case_arrays[right][method]
            ablation['methods'][method]=comparison(b,a,b[indices].mean(axis=1),a[indices].mean(axis=1),grouped[left]['direction'],args.confidence)
        summary['representation_ablation']=ablation
    return summary


def write_csv(summary, path):
    columns=['problem','contest_id','method','score_direction','case_count','solver_seed_count','run_count','invalid_count',
             'mean_score','mean_initial_score','mean_evaluations',
             'mean_solver_elapsed_seconds','max_solver_elapsed_seconds','mean_process_wall_seconds','max_process_wall_seconds',
             'solver_budget_overrun_count','solver_budget_material_overrun_count','max_solver_budget_overrun_seconds',
             'process_budget_overrun_count','process_budget_material_overrun_count','max_process_budget_overrun_seconds',
             'official_time_limit_seconds','process_wall_above_official_limit_count']
    for reference in ['baseline','hc','sa']:
        columns += [f'vs_{reference}_{key}' for key in ['gain_percent','ci_low','ci_high','wins','ties','losses']]
    with path.open('w',newline='') as file:
        writer=csv.DictWriter(file,fieldnames=columns,extrasaction='ignore');writer.writeheader()
        for problem,group in summary['problems'].items():
            for method,stats in group['methods'].items():
                row={**stats,'problem':problem,'contest_id':group['contest_id'],'method':method,
                     'score_direction':group['score_direction'],'case_count':group['case_count'],
                     'solver_seed_count':group['solver_seed_count']}
                for reference,compare in stats['comparisons'].items():
                    for field in ['gain_percent','wins','ties','losses']:
                        row[f'vs_{reference}_{field}']=compare[field]
                    interval=compare['gain_percent_ci']
                    if interval:
                        row[f'vs_{reference}_ci_low'],row[f'vs_{reference}_ci_high']=interval
                writer.writerow(row)


def make_plot(summary, path):
    import matplotlib
    matplotlib.use('Agg')
    import matplotlib.pyplot as plt
    groups=list(summary['problems'].items())
    columns=2 if len(groups)>1 else 1; rows=math.ceil(len(groups)/columns)
    fig,axes=plt.subplots(rows,columns,figsize=(12,2.75*rows+1.25),squeeze=False)
    fig.patch.set_facecolor('#F7F9FC')
    fig.suptitle('Common search: improvement over the same initial solution',
                 fontsize=16,fontweight='bold',x=0.05,ha='left',y=0.99,color='#14283D')
    count=summary['unique_contest_count'];representations=summary['representation_count']
    budget_note='Paired case bootstrap; 95% intervals' if close(summary['bootstrap']['confidence'],.95) else f"Paired case bootstrap; {summary['bootstrap']['confidence']*100:g}% intervals"
    fig.text(.05,.958,f'{count} contests · {representations} representations · {budget_note}',fontsize=10,color='#586A7A')
    for ax,(problem,group) in zip(axes.flat,groups):
        methods=[m for m in order_methods(group['methods']) if m!='baseline']
        ax.set_facecolor('white')
        ax.axvline(0,color='#AAB6C2',lw=1,zorder=0)
        xs=[]
        for y,method in enumerate(methods):
            compare=group['methods'][method]['comparisons']['baseline']
            value=compare['gain_percent']; interval=compare['gain_percent_ci']
            if value is None or interval is None:
                ax.text(.5,y,'ratio undefined',transform=ax.get_yaxis_transform(),ha='center',fontsize=9)
                continue
            lo,hi=interval;xs.extend([value,lo,hi])
            color=COLORS.get(method,'#546E7A')
            # Percentile intervals need not include the point estimate. Draw
            # endpoints directly rather than passing a negative xerr to mpl.
            ax.plot([lo,hi],[y,y],color=color,lw=2.4,alpha=.8,zorder=2)
            ax.plot([lo,lo],[y-.07,y+.07],color=color,lw=1.4)
            ax.plot([hi,hi],[y-.07,y+.07],color=color,lw=1.4)
            ax.scatter([value],[y],color=color,s=45,zorder=3)
        ax.set_yticks(range(len(methods)),[LABELS.get(m,m) for m in methods],fontsize=9)
        ax.set_ylim(len(methods)-.5,-.7)
        label=f"{group['contest_id'].upper()} · {TITLES.get(problem,problem)}"
        ax.set_title(label,loc='left',fontsize=11,fontweight='bold',color='#233D55',pad=10)
        seed_word='seed' if group['solver_seed_count']==1 else 'seeds'
        case_word='case' if group['case_count']==1 else 'cases'
        ax.text(1,1.02,f"{group['case_count']} {case_word} × {group['solver_seed_count']} {seed_word}",transform=ax.transAxes,ha='right',fontsize=8,color='#647585')
        if xs:
            low=min(0.,min(xs));high=max(0.,max(xs));span=max(high-low,.002)
            ax.set_xlim(low-.08*span,high+.18*span)
        ax.grid(axis='x',alpha=.2,lw=.7)
        ax.set_xlabel('Official score gain (%)',fontsize=9,color='#435A6F')
        ax.tick_params(axis='x',labelsize=8)
        ax.spines[['top','right','left']].set_visible(False)
        ax.spines['bottom'].set_color('#CCD5DE')
    for ax in list(axes.flat)[len(groups):]:
        ax.set_visible(False)
    footer='Each panel uses its own x scale. Initial scores are checked per case/seed.'
    if summary.get('representation_ablation'):
        footer+=' AHC004 decoder ablation is not an independent contest.'
    fig.text(.05,.018,footer,fontsize=9,color='#586A7A')
    fig.subplots_adjust(left=.14,right=.97,top=.90,bottom=.08,hspace=.75,wspace=.38)
    fig.savefig(path,dpi=180,facecolor=fig.get_facecolor(),bbox_inches='tight')
    plt.close(fig)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run',type=Path,help='Directory containing runs.jsonl and manifest.json')
    parser.add_argument('--output-dir',type=Path)
    parser.add_argument('--bootstrap-samples',type=int,default=10000)
    parser.add_argument('--confidence',type=float,default=.95)
    parser.add_argument('--seed',type=int,default=20261121)
    parser.add_argument('--overrun-tolerance-ms',type=float,default=10.)
    parser.add_argument('--overrun-tolerance-fraction',type=float,default=.01)
    parser.add_argument('--no-plot',action='store_true')
    args=parser.parse_args();args.run=args.run.resolve()
    if args.bootstrap_samples<100 or not 0<args.confidence<1:
        parser.error('at least 100 bootstrap replicates and 0 < confidence < 1 required')
    if args.overrun_tolerance_ms<0 or args.overrun_tolerance_fraction<0:
        parser.error('overrun tolerances must be nonnegative')
    output=(args.output_dir or args.run).resolve();output.mkdir(parents=True,exist_ok=True)
    rows,grouped,manifest,validation,source_hash=read_and_validate(args.run)
    if validation['errors']:
        result={'schema_version':1,'status':'validation_failed','runs_sha256':source_hash,'validation':validation,
                'note':'No invalid or unpaired run was excluded to produce optimistic performance estimates.'}
        (output/'summary.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
        # Remove only obsolete files owned by this summarizer, never raw runs.
        for filename in ['summary.csv','comparison.png']:
            (output/filename).unlink(missing_ok=True)
        print(json.dumps({'status':'validation_failed','errors':validation['errors'],'summary':str(output/'summary.json')},ensure_ascii=False))
        return 1
    summary=build_summary(grouped,manifest,validation,args,source_hash)
    (output/'summary.json').write_text(json.dumps(summary,ensure_ascii=False,indent=2,allow_nan=False)+'\n')
    write_csv(summary,output/'summary.csv')
    if not args.no_plot:
        make_plot(summary,output/'comparison.png')
    print(json.dumps({'status':'ok','runs':len(rows),'representations':len(grouped),
                      'unique_contests':summary['unique_contest_count'],'summary':str(output/'summary.json'),
                      'plot':None if args.no_plot else str(output/'comparison.png')}))
    return 0


if __name__=='__main__':
    sys.exit(main())
