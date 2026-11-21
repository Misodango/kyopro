#!/usr/bin/env python3
"""Summarize frozen-code experiments and compare against historical ranks."""
import os
os.environ.setdefault('OPENBLAS_NUM_THREADS','1')
os.environ.setdefault('OMP_NUM_THREADS','1')
from pathlib import Path
import csv,datetime,hashlib,json
import numpy as np

ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'results/random_holdout'
BOOTSTRAPS=10000

def read_experiment(name):
    folder=OUT/name;meta=json.loads((folder/'manifest.json').read_text())
    rows=[json.loads(s) for s in (folder/'runs.jsonl').read_text().splitlines()]
    if len(rows)!=meta['expected_runs']:raise ValueError(f'{name}: incomplete experiment')
    if any(not r.get('valid') or not r.get('score_agrees') for r in rows):raise ValueError(f'{name}: invalid output')
    official=json.loads((folder/'official_wasm_validation.json').read_text())
    if official['runs']!=len(rows) or official['errors']:raise ValueError(f'{name}: official scorer mismatch')
    keys=[(r['problem'],r['case'],r['method'],r['solver_seed']) for r in rows]
    if len(set(keys))!=len(keys):raise ValueError(f'{name}: duplicate run')
    for p in meta['problems']:
        expected={v['case']:v['sha256'] for v in meta['inputs'][p]}
        for method in ['baseline','portfolio']:
            got={r['case']:r['input_sha256'] for r in rows if r['problem']==p and r['method']==method}
            if got!=expected:raise ValueError(f'{name}/{p}/{method}: mismatched input set')
    return rows,meta

def metrics(rows):
    v=np.array([r['score'] for r in rows],dtype=np.float64)
    result={'cases':len(rows),'total_score':int(v.sum()),'mean_score':float(v.mean()),'mean_process_seconds':float(np.mean([r['process_wall_seconds'] for r in rows])),'max_process_seconds':float(max(r['process_wall_seconds'] for r in rows))}
    for field in ['cost','operations','remaining_oni','removed_fuku','correct_probability','mean_correct_probability','installed_sorters','reachable_processors']:
        a=[r['checker'][field] for r in rows if field in r['checker']]
        if len(a)==len(rows):result['mean_'+field]=float(np.mean(a))
    return result

def curve(problem):
    prefix='ahc028-ale-bench' if problem=='ahc028' else 'ahc042-ale'
    with (OUT/f'standings/{prefix}-standings_scores.csv').open() as f:
        pairs=[(int(r['rank']),int(r['score'])) for r in csv.DictReader(f)]
    with (OUT/f'standings/{prefix}-performance.csv').open() as f:
        perf={int(r['rank']):int(r['performance']) for r in csv.DictReader(f)}
    if any(pairs[i][0]>=pairs[i+1][0] or pairs[i][1]<=pairs[i+1][1] for i in range(len(pairs)-1)):raise ValueError('Invalid compressed standings curve')
    def lookup(score):
        for rank,value in pairs:
            if value<=score:return {'rank':rank,'historical_performance_at_rank':perf[rank]}
        raise ValueError('Score below published range')
    results=json.loads((OUT/f'standings/{problem}-results.json').read_text())
    rated=[r for r in results if r['IsRated']]
    return lookup,{'positive_score_entrants':pairs[-1][0]-1,'rated_entries':len(rated),'unique_score_groups':len(pairs),'source':f'standings/{prefix}-standings_scores.csv'}

def summarize_absolute(rows,problem,exact):
    lookup,field=curve(problem);result={'problem':problem,'comparison':'original150_exact_score_mapping' if exact else '97_local_cases_projected_to150','field':field}
    for method in ['baseline','portfolio']:
        subset=sorted([r for r in rows if r['problem']==problem and r['method']==method],key=lambda r:r['case'])
        data=metrics(subset);comparison=data['total_score'] if exact else data['mean_score']*150
        data['comparison_score']=comparison;data.update(lookup(comparison));result[method]=data
    result['score_gain_percent']=100*(result['portfolio']['total_score']/result['baseline']['total_score']-1)
    return result

def summarize_relative(rows):
    subset={method:sorted([r for r in rows if r['problem']=='ahc051' and r['method']==method],key=lambda r:int(r['case'])) for method in ['baseline','portfolio']}
    plan=json.loads((OUT/'system_sample.json').read_text());selected=sorted(c['index'] for c in plan['cases'])
    if any([int(r['case']) for r in subset[m]]!=selected for m in subset):raise ValueError('System sample case join failed')
    with (OUT/'standings/ahc051-result.csv').open() as f:
        reader=csv.reader(f);meta=next(reader);reference_rows=list(reader)
    if meta[:2]!=['min','1000000000']:raise ValueError('Unexpected reference scoring')
    names=[r[0] for r in reference_rows]
    raw=np.array([[int(x) for x in r[1:]] for r in reference_rows],dtype=np.int64)
    if raw.shape!=(1183,2000):raise ValueError('Unexpected reference dimensions')
    valid=raw>=0;best=np.min(np.where(valid,raw,np.iinfo(np.int64).max),axis=0)
    if (best<=0).any():raise ValueError('Zero/negative normalizer requires separate treatment')
    # Exact half-up rational rounding, without Python round or float ties.
    denominator=np.where(valid,raw,1)
    ref=np.where(valid,(2*1000000000*best[None,:]+denominator)//(2*denominator),0)
    totals=ref.sum(axis=1);reference_subset=ref[:,selected]
    official={r['UserScreenName']:r for r in json.loads((OUT/'standings/ahc051-results.json').read_text())}
    mismatch=[];matched=0
    for name,total in zip(names,totals):
        if name in official:
            matched+=1
            rank=1+int(np.sum(totals>total))
            if rank!=official[name]['Place']:mismatch.append(name)
    if mismatch:raise ValueError('Historical relative ranks did not reconstruct')
    N=raw.shape[1];n=len(selected)
    # Fixed control field: all1183 submitted rows, invalid case contributions are0.
    field_mean=ref.mean(axis=0);field_full_mean=float(field_mean.mean())
    field_sample=field_mean[selected]
    result={'problem':'ahc051','cases':n,'system_population_cases':N,'reference_rows':len(names),'positive_score_entrants':int(np.sum(totals>0)),'all_failed_entrants':int(np.sum(totals==0)),'official_rank_matches':matched,'official_rank_mismatches':len(mismatch),'control_variate':{'beta':1,'field':'all1183historicalrows; invalidcasecontributes0','formula':'2000 * (mean_sample(ours_relative - field_mean) + mean_population(field_mean))','bootstrap':'10000 paired resamples of100casecolumns, ordinary bootstrap without finite-population correction','selection_seed':20261121}}
    own={};residual={};boot_subset={m:[] for m in subset};boot_projected={m:[] for m in subset};boot_scores={m:[] for m in subset}
    for method,a in subset.items():
        data=metrics(a);scores=np.array([r['score'] for r in a],dtype=np.int64)
        if np.any(scores<=0):raise ValueError('Unexpected zero/negative absolute score')
        if np.any(scores<best[selected]):raise ValueError('Our solution updates the historical minimum; re-normalization required')
        own[method]=(2*1000000000*best[selected]+scores)//(2*scores)
        relative_total=int(own[method].sum())
        data.update({'raw_error_mean':data['mean_score']/1e9,'correct_sorting_probability_mean':1-data['mean_score']/1e9,'subset_relative_total':relative_total,'subset_rank':1+int(np.sum(reference_subset.sum(axis=1)>relative_total)),'beats_historical_case_minimum':False})
        residual[method]=own[method]-field_sample
        projected=N*(field_full_mean+float(residual[method].mean()))
        data.update({'projected_full_relative_total':projected,'projected_full_rank':1+int(np.sum(totals>projected))});result[method]=data
    rng=np.random.default_rng(20261121)
    # Same sampled cases for every historical entrant and both tested methods.
    for begin in range(0,BOOTSTRAPS,200):
        count=min(200,BOOTSTRAPS-begin)
        weights=rng.multinomial(n,np.full(n,1/n),size=count).astype(np.float64)
        ref_boot=weights@reference_subset.astype(np.float64).T
        for method in subset:
            our_boot=weights@own[method].astype(np.float64)
            boot_subset[method].extend(1+np.sum(ref_boot>our_boot[:,None],axis=1))
            projected=N*(field_full_mean+(weights@residual[method])/n)
            boot_scores[method].extend(projected)
            boot_projected[method].extend(1+np.sum(totals[None,:]>projected[:,None],axis=1))
    for method in subset:
        for key,values in [('subset_rank',boot_subset[method]),('projected_full_rank',boot_projected[method]),('projected_full_relative_total',boot_scores[method])]:
            result[method][key+'_bootstrap95']=[float(x) for x in np.quantile(values,[.025,.975])]
    result['relative_score_gain_percent']=100*(result['portfolio']['subset_relative_total']/result['baseline']['subset_relative_total']-1)
    result['absolute_error_reduction_percent']=100*(1-result['portfolio']['mean_score']/result['baseline']['mean_score'])
    return result

def main():
    main_rows,main_meta=read_experiment('main');original_rows,original_meta=read_experiment('original150')
    selection=json.loads((OUT/'selection.json').read_text())
    for f,h in main_meta['source_sha256'].items():
        if hashlib.sha256((ROOT/f).read_bytes()).hexdigest()!=h:raise ValueError('Source changed: '+f)
    if main_meta['binary_sha256']!=original_meta['binary_sha256']:raise ValueError('Different binaries')
    all_rows=main_rows+original_rows
    summary={'status':'ok','created_utc':datetime.datetime.now(datetime.timezone.utc).isoformat(),'selection':selection,'protocol':{'method':'portfolio','seconds':1.8,'official_limit_seconds':2,'solver_seed':0,'workers':1,'adapter_and_engine_tuning_after_holdout':False},'validation':{'runs':len(all_rows),'invalid':0,'official_wasm_scoring_agreements':len(all_rows),'local_processes_over2seconds':sum(r['process_wall_seconds']>2 for r in all_rows),'max_process_seconds':max(r['process_wall_seconds'] for r in all_rows),'frozen_source_files':len(main_meta['source_sha256']),'engine_unchanged':all(hashlib.sha256((ROOT/f).read_bytes()).hexdigest()==h for f,h in selection['engine_files'].items())},'original_contest':{p:summarize_absolute(original_rows,p,True) for p in ['ahc028','ahc042']},'local_holdout':{p:summarize_absolute(main_rows,p,False) for p in ['ahc028','ahc042']},'ahc051_system_sample':summarize_relative(main_rows),'effort':{'ahc028':{'adapter_lines':100,'implementation_and_development_seconds':240},'ahc042':{'adapter_lines':114,'implementation_and_development_seconds':212},'ahc051':{'adapter_lines':195,'implementation_and_development_seconds':408}},'limitations':['The CPU and sandbox are not the AtCoder judge; ranks map observed scores, not an actual submission.','AHC051 uses only100of2000originalcases; full-rank projection and intervals are estimates.','The three adapters were created by parallel AI workers; elapsed authoring time is not a measured human effort.','Problem-specific constructive decoders still provide substantial domain knowledge.']}
    (OUT/'summary.json').write_text(json.dumps(summary,ensure_ascii=False,indent=2)+'\n')
    print(json.dumps({'validation':summary['validation'],'original_contest':summary['original_contest'],'ahc051_system_sample':summary['ahc051_system_sample']},ensure_ascii=False))
if __name__=='__main__':main()
