#!/usr/bin/env python3
"""AHC001 finite-candidate MILP with a known feasible MIP start via highspy.

Uses the same build_pool() as milp001.py. Default warm start sets every binary
variable, including zeros. --cold-start provides a same-backend control.
The model is exact only within the anchor-containing candidate pool.

Public APIs: https://ergo-code.github.io/HiGHS/stable/guide/further/#MIP
https://ergo-code.github.io/HiGHS/stable/interfaces/python/example-py/
https://ergo-code.github.io/HiGHS/stable/structures/structs/HighsSolution/
"""
from __future__ import annotations
import time
SCRIPT_STARTED=time.perf_counter()
import argparse
import hashlib
import importlib.metadata
import json
import math
from pathlib import Path
import subprocess
import sys

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from tools.ahc001 import check
from tools.milp001 import build_pool


def _finite(value):
    return float(value) if value is not None and math.isfinite(value) else None


def _pool_digest(pool,owners,values):
    # float.hex preserves the exact coefficient rather than a rounded display.
    content=[[owner,list(rect),float(value).hex()]
             for owner,rect,value in zip(owners,pool,values)]
    encoded=json.dumps(content,separators=(',',':')).encode()
    return hashlib.sha256(encoded).hexdigest()


def prepare_model(input_text,baseline_text,candidates=24,seed=0):
    """Build the same candidate MILP and verify the supplied complete MIP start."""
    import numpy as np
    from scipy.sparse import coo_matrix
    tokens=list(map(int,input_text.split()))
    if not tokens:raise ValueError('empty input')
    n=tokens[0]
    if n<1 or len(tokens)!=1+3*n:raise ValueError('invalid input size')
    points=[tokens[1+3*i:4+3*i] for i in range(n)]
    raw=list(map(int,baseline_text.split()))
    if len(raw)!=4*n:raise ValueError('invalid baseline size')
    baseline=[raw[4*i:4*i+4] for i in range(n)]
    baseline_check=check(input_text,baseline_text)
    if not baseline_check['valid']:raise ValueError('baseline is not a legal AHC001 output')
    for i,((x,y,_),(left,bottom,right,top)) in enumerate(zip(points,baseline)):
        if not(left<=x<right and bottom<=y<top):
            raise ValueError(f'baseline rectangle {i} omits its anchor; unsupported pool representation')
    if candidates<2:raise ValueError('candidates must be at least 2')
    pool,owners,values,counts=build_pool(points,baseline,candidates,seed)
    rectangles=np.asarray(pool,dtype=np.int64)
    who=np.asarray(owners,dtype=np.int64)
    values_array=np.asarray(values,dtype=np.float64)
    columns=len(pool)
    row=list(owners);col=list(range(columns));coefficient=[1.]*columns
    lower=[1.]*n;upper=[1.]*n;rows=n
    for a in range(columns):
        overlap=((who>who[a]) & (rectangles[:,0]<rectangles[a,2]) &
                 (rectangles[:,2]>rectangles[a,0]) & (rectangles[:,1]<rectangles[a,3]) &
                 (rectangles[:,3]>rectangles[a,1]))
        for b in np.flatnonzero(overlap):
            row.extend([rows,rows]);col.extend([a,int(b)]);coefficient.extend([1.,1.])
            lower.append(-np.inf);upper.append(1.);rows+=1
    matrix=coo_matrix((coefficient,(row,col)),shape=(rows,columns)).tocsc()
    lower=np.asarray(lower,dtype=np.float64);upper=np.asarray(upper,dtype=np.float64)
    start=np.zeros(columns,dtype=np.float64);baseline_indices=[]
    lookup={(owner,tuple(rect)):j for j,(owner,rect) in enumerate(zip(owners,pool))}
    for i,rect in enumerate(baseline):
        j=lookup.get((i,tuple(rect)))
        if j is None:raise ValueError('candidate pool omitted a baseline rectangle')
        baseline_indices.append(j);start[j]=1.
    activity=np.asarray(matrix@start)
    if not(np.all(activity>=lower) and np.all(activity<=upper)):
        raise ValueError('baseline candidate selection violates the constructed MILP')
    start_satisfaction=float(values_array@start)
    start_score=math.floor(1e9*start_satisfaction/n+.5)
    if start_score!=baseline_check['score']:
        raise ValueError('candidate objective disagrees with independent baseline score')
    return dict(n=n,pool=pool,owners=owners,values=values_array,counts=counts,
                matrix=matrix,lower=lower,upper=upper,start=start,
                baseline_indices=baseline_indices,baseline_check=baseline_check,
                candidate_pool_sha256=_pool_digest(pool,owners,values),
                candidate_value_sum=math.fsum(values),baseline_value_sum=start_satisfaction)


def solve(input_text,baseline_text,seconds=1.,candidates=24,seed=0,
          warm_start=True,threads=1,solver_log=None):
    """Solve and independently validate; the returned output never degrades baseline."""
    call_started=time.perf_counter()
    if not math.isfinite(seconds) or seconds<=0:raise ValueError('seconds must be finite and positive')
    if threads<1:raise ValueError('threads must be positive')
    import_started=time.perf_counter()
    import numpy as np
    import scipy
    try:
        import highspy
    except ImportError as exc:
        raise RuntimeError('The optional public highspy package is required; install it before running this backend.') from exc
    from scipy.sparse import coo_matrix  # imports are measured before construction
    import_seconds=time.perf_counter()-import_started
    construction_started=time.perf_counter()
    model=prepare_model(input_text,baseline_text,candidates,seed)
    n=model['n'];matrix=model['matrix'];rows,columns=matrix.shape
    construction_seconds=time.perf_counter()-construction_started

    setup_started=time.perf_counter()
    highs=highspy.Highs()
    def require_ok(status,operation):
        if status!=highspy.HighsStatus.kOk:
            raise RuntimeError(f'HiGHS {operation} returned {status}')
    require_ok(highs.setOptionValue('threads',int(threads)),'set threads')
    require_ok(highs.setOptionValue('random_seed',int(seed)),'set random seed')
    require_ok(highs.setOptionValue('time_limit',float(seconds)),'set time limit')
    require_ok(highs.setOptionValue('mip_rel_gap',1e-5),'set relative gap')
    require_ok(highs.setOptionValue('log_to_console',False),'disable console log')
    require_ok(highs.setOptionValue('output_flag',bool(solver_log)),'set output flag')
    if solver_log:
        log_path=Path(solver_log);log_path.parent.mkdir(parents=True,exist_ok=True)
        require_ok(highs.setOptionValue('log_file',str(log_path)),'set log file')

    lp=highspy.HighsLp()
    lp.num_col_=columns;lp.num_row_=rows
    lp.sense_=highspy.ObjSense.kMinimize
    lp.col_cost_=-model['values']
    lp.col_lower_=np.zeros(columns,dtype=np.float64)
    lp.col_upper_=np.ones(columns,dtype=np.float64)
    lp.row_lower_=model['lower'];lp.row_upper_=model['upper']
    lp.integrality_=[highspy.HighsVarType.kInteger]*columns
    lp.a_matrix_.format_=highspy.MatrixFormat.kColwise
    lp.a_matrix_.start_=matrix.indptr
    lp.a_matrix_.index_=matrix.indices
    lp.a_matrix_.value_=matrix.data
    require_ok(highs.passModel(lp),'pass model')
    setup_seconds=time.perf_counter()-setup_started

    start_status=None;warm_seconds=0.
    if warm_start:
        warm_started=time.perf_counter()
        initial=highspy.HighsSolution()
        initial.col_value=model['start'].tolist()
        initial.row_value=(matrix@model['start']).tolist()
        initial.value_valid=True
        start_status=highs.setSolution(initial)
        require_ok(start_status,'set complete baseline solution')
        warm_seconds=time.perf_counter()-warm_started

    run_started=time.perf_counter();run_status=highs.run()
    solver_seconds=time.perf_counter()-run_started
    info=highs.getInfo();solution=highs.getSolution();status=highs.getModelStatus()
    solution_values=list(solution.col_value)
    solution_present=bool(solution.value_valid and len(solution_values)==columns)
    returned_text=baseline_text;verification=model['baseline_check'];used=False
    candidate_check=None;selected_indices=[];validation_error=None
    vector_objective=None;integrality_error=None;solver_selected_objective=None
    if solution_present:
        vector=np.asarray(solution_values,dtype=np.float64)
        if not np.all(np.isfinite(vector)):
            validation_error='nonfinite solution vector'
        else:
            vector_objective=float((-model['values'])@vector)
            integrality_error=float(np.max(np.abs(vector-np.rint(vector))))
            if integrality_error>1e-5:
                validation_error='noninteger solution vector'
            else:
                rounded=np.rint(vector)
                activity=matrix@rounded
                if not(np.all((rounded>=0)&(rounded<=1)) and
                       np.all(activity>=model['lower']) and np.all(activity<=model['upper'])):
                    validation_error='rounded binary solution violates constructed MILP'
                else:
                    selected_indices=np.flatnonzero(rounded>.5).astype(int).tolist()
                    chosen=[[] for _ in range(n)]
                    for j in selected_indices:chosen[model['owners'][j]].append(model['pool'][j])
                    if any(len(x)!=1 for x in chosen):
                        validation_error='not exactly one rectangle per item'
                    else:
                        trial=''.join(' '.join(map(str,x[0]))+'\n' for x in chosen)
                        candidate_check=check(input_text,trial)
                        solver_selected_objective=float((-model['values'])@rounded)
                        if not candidate_check['valid']:
                            validation_error=candidate_check.get('error','independent checker rejected output')
                        elif candidate_check['score']>=verification['score']:
                            returned_text=trial;verification=candidate_check;used=True
                        else:
                            validation_error='valid solver incumbent worse than retained baseline'
    else:
        validation_error='no valid primal solution vector reported'
    dual_bound=_finite(getattr(info,'mip_dual_bound',None)) if info.valid else None
    # A dual bound is a bound for this finite pool only. The baseline can be a
    # better primal bound than the solver's own incumbent in a cold-start run.
    retained_satisfaction=verification['satisfaction']*n
    retained_gap=None
    if dual_bound is not None and retained_satisfaction>0:
        retained_gap=max(0.,(-dual_bound-retained_satisfaction)/retained_satisfaction)
    report={
        'problem':'ahc001','method':'finite_candidate_highspy_warm' if warm_start else 'finite_candidate_highspy_cold',
        'score':verification['score'],'initial_score':model['baseline_check']['score'],'valid':verification['valid'],
        'improved_over_baseline':verification['score']>model['baseline_check']['score'],
        'used_solver_incumbent':used,'warm_start_requested':warm_start,
        'warm_start_api_status':None if start_status is None else str(start_status),
        'warm_start_model_feasible':True,'warm_start_nonzero_count':n,
        'warm_start_complete_variable_count':columns if warm_start else 0,
        'warm_start_objective':-model['baseline_value_sum'],
        'candidate_count':columns,'model_num_rows':rows,'model_num_nonzeros':int(matrix.nnz),
        'conflict_constraints':rows-n,'pool_per_item_min':min(model['counts']),
        'pool_per_item_max':max(model['counts']),'candidate_pool_sha256':model['candidate_pool_sha256'],
        'candidate_value_sum':model['candidate_value_sum'],'baseline_value_sum':model['baseline_value_sum'],
        'solver_budget_seconds':seconds,'imports_seconds':import_seconds,'construction_seconds':construction_seconds,
        'highs_setup_seconds':setup_seconds,'warm_start_seconds':warm_seconds,'solver_seconds':solver_seconds,
        'solve_call_seconds':time.perf_counter()-call_started,'highs_runtime_seconds':float(highs.getRunTime()),
        'threads':threads,'solver_seed':seed,'candidate_seed':seed,'candidates_target':candidates,
        'run_api_status':str(run_status),'model_status':str(status),'message':highs.modelStatusToString(status),
        'solver_info_valid':bool(info.valid),'solver_solution_present':solution_present,
        'solver_primal_status':highs.solutionStatusToString(info.primal_solution_status),
        'solver_objective':_finite(info.objective_function_value) if solution_present else None,
        'solution_vector_objective':vector_objective,'selected_binary_objective':solver_selected_objective,
        'solver_selected_candidate_indices':selected_indices,
        'solver_output_valid':bool(candidate_check and candidate_check['valid']),
        'solver_output_score':None if candidate_check is None else candidate_check['score'],
        'solver_output_validation_error':validation_error,'integrality_error':integrality_error,
        'mip_gap':_finite(getattr(info,'mip_gap',None)) if info.valid else None,
        'mip_dual_bound':dual_bound,'mip_node_count':int(info.mip_node_count) if info.valid else None,
        'retained_output_pool_gap':retained_gap,'mip_rel_gap_tolerance':1e-5,
        'pool_optimal_within_gap_tolerance':status==highspy.HighsModelStatus.kOptimal,
        'full_AHC_optimality_proven':False,'highs_version':highs.version(),
        'highspy_package_version':importlib.metadata.version('highspy'),'numpy_version':np.__version__,
        'scipy_version':scipy.__version__,'input_sha256':hashlib.sha256(input_text.encode()).hexdigest(),
        'baseline_sha256':hashlib.sha256(baseline_text.encode()).hexdigest(),
        'candidate_generator_file_sha256':hashlib.sha256((ROOT/'tools/milp001.py').read_bytes()).hexdigest(),
        'backend_file_sha256':hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
    }
    return returned_text,report


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input',type=Path);parser.add_argument('--baseline',type=Path)
    parser.add_argument('--seconds',type=float,default=1.)
    parser.add_argument('--candidates',type=int,default=24);parser.add_argument('--seed',type=int,default=0)
    parser.add_argument('--threads',type=int,default=1);parser.add_argument('--cold-start',action='store_true')
    parser.add_argument('--solver-log',type=Path);parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--report',type=Path)
    args=parser.parse_args();input_text=args.input.read_text();baseline_seconds=0.
    if args.baseline:baseline=args.baseline.read_text()
    else:
        begin=time.perf_counter()
        p=subprocess.run([str(ROOT/'bin/ahc-solve'),'--problem','ahc001','--method','baseline'],
                         input=input_text,text=True,capture_output=True,check=True)
        baseline=p.stdout;baseline_seconds=time.perf_counter()-begin
    output,report=solve(input_text,baseline,args.seconds,args.candidates,args.seed,
                        not args.cold_start,args.threads,args.solver_log)
    report['baseline_process_seconds']=baseline_seconds
    args.output.parent.mkdir(parents=True,exist_ok=True);args.output.write_text(output)
    # Includes imports, input read, baseline creation, construction, solving,
    # validation, and solution-file write; excludes interpreter startup and
    # writing this JSON report. For process wall time use an external timer.
    report['script_elapsed_seconds']=time.perf_counter()-SCRIPT_STARTED
    if args.report:
        args.report.parent.mkdir(parents=True,exist_ok=True)
        args.report.write_text(json.dumps(report,indent=2,allow_nan=False)+'\n')
    print(json.dumps(report,allow_nan=False))

if __name__=='__main__':main()
