#!/usr/bin/env python3
"""Fetch the public official Wasm and unchanged ranking data used by this experiment.

Existing files are reused. No login, credential, or protected endpoint is used.
Delivered input/output files already suffice for Python rechecking; this script
is needed only when regenerating inputs or rerunning official Wasm checks.
"""
from pathlib import Path
import concurrent.futures,hashlib,io,json,urllib.request,zipfile
ROOT=Path(__file__).resolve().parents[1]
RESEARCH=ROOT/'.research/random_holdout'
STANDINGS=ROOT/'results/random_holdout/standings'

def fetch(url,path):
    path.parent.mkdir(parents=True,exist_ok=True)
    if not path.exists():
        request=urllib.request.Request(url,headers={'User-Agent':'AHC-Lab-reproducible-research/1.0'})
        with urllib.request.urlopen(request,timeout=60) as response:
            content=response.read(35*1024*1024+1)
        if len(content)>35*1024*1024:raise ValueError('Download exceeds expected bound')
        path.write_bytes(content)
    content=path.read_bytes()
    return {'url':url,'path':str(path.relative_to(ROOT)),'bytes':len(content),'sha256':hashlib.sha256(content).hexdigest()}

def main():
    jobs=[]
    for problem,slug in [('ahc028','fWRno7xB'),('ahc042','cnhLtdRT'),('ahc051','jdd9gfQC')]:
        jobs.extend([(f'https://img.atcoder.jp/{problem}/{slug}.js',RESEARCH/f'{slug}.mjs'),(f'https://img.atcoder.jp/{problem}/{slug}_bg.wasm',RESEARCH/f'{slug}_bg.wasm')])
    jobs.extend((f'https://img.atcoder.jp/ahc_standings/ahc051/{name}.csv',STANDINGS/f'ahc051-{name}.csv') for name in ['input','result'])
    jobs.extend((f'https://atcoder.jp/contests/{p}/results/json',STANDINGS/f'{p}-results.json') for p in ['ahc028','ahc042','ahc051'])
    receipts=[]
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        for receipt in pool.map(lambda x:fetch(*x),jobs):receipts.append(receipt)
    for p,prefix in [('ahc028','ahc028-ale-bench'),('ahc042','ahc042-ale')]:
        archive=RESEARCH/f'{p}-ale.zip';receipts.append(fetch(f'https://huggingface.co/datasets/SakanaAI/ALE-Bench/resolve/main/{p}.zip',archive))
        with zipfile.ZipFile(archive) as z:
            for name in ['data.json','standings_scores.csv','performance.csv']:
                members=[n for n in z.namelist() if Path(n).name==name]
                if len(members)!=1:raise ValueError('Ambiguous archive member '+name)
                content=z.read(members[0]);destination=STANDINGS/f'{prefix}-{name}'
                if destination.exists() and destination.read_bytes()!=content:raise ValueError('Existing source differs; review version before replacing.')
                destination.write_bytes(content)
            data=json.loads((STANDINGS/f'{prefix}-data.json').read_text())
            seeds=[str(s) for s in data['seeds']['private']]
            destination=STANDINGS/f'{p}-ale-private-seeds-strings.json'
            if destination.exists() and json.loads(destination.read_text())!=seeds:raise ValueError('Existing seed list differs.')
            destination.write_text(json.dumps(seeds,indent=2)+'\n')
    (STANDINGS/'reproduction_fetch_manifest.json').write_text(json.dumps(receipts,indent=2)+'\n')
    print(json.dumps({'retrieved_or_reused':len(receipts),'wasm_directory':str(RESEARCH),'ranking_directory':str(STANDINGS)}))

if __name__=='__main__':main()
