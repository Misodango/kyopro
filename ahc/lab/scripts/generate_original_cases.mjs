#!/usr/bin/env node
// Reproduce the original private test inputs from AtCoder-provided ALE-Bench seeds.
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import {fileURLToPath,pathToFileURL} from 'node:url';
const root=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'..');
const hash=x=>crypto.createHash('sha256').update(x).digest('hex');
for(const [problem,slug] of [['ahc028','fWRno7xB'],['ahc042','cnhLtdRT']]){
  const js=path.join(root,`.research/random_holdout/${slug}.mjs`);
  const wasm=path.join(root,`.research/random_holdout/${slug}_bg.wasm`);
  const m=await import(pathToFileURL(js));m.initSync(fs.readFileSync(wasm));
  const generate=seed=>{
    if(problem==='ahc028')return m.gen(seed);
    const option=new m.GenOption();const result=m.gen(seed,option);option.free();return result;
  };
  const checks=[];
  for(let i=0;i<3;i++){
    const generated=generate(String(i));
    const expected=fs.readFileSync(path.join(root,`data/${problem}/${String(i).padStart(4,'0')}.txt`),'utf8');
    if(generated!==expected)throw new Error(`${problem} bundled verification failed for ${i}`);
    checks.push({seed:String(i),byte_identical:true,sha256:hash(generated)});
  }
  const seedFile=path.join(root,`results/random_holdout/standings/${problem}-ale-private-seeds-strings.json`);
  const seeds=JSON.parse(fs.readFileSync(seedFile));
  if(seeds.length!==150 || seeds.some(s=>typeof s!=='string'))throw new Error('Expected 150 exact decimal strings.');
  const destination=path.join(root,`data/original_contest/${problem}`);fs.mkdirSync(destination,{recursive:true});
  const cases=[];
  for(let i=0;i<seeds.length;i++){
    const text=generate(seeds[i]);const file=String(i).padStart(4,'0')+'.txt';const p=path.join(destination,file);
    if(fs.existsSync(p)&&fs.readFileSync(p,'utf8')!==text)throw new Error('Refusing a changed original input.');
    fs.writeFileSync(p,text);cases.push({case:String(i).padStart(4,'0'),seed:seeds[i],path:path.relative(root,p),sha256:hash(text),bytes:Buffer.byteLength(text)});
  }
  const manifest={created_utc:new Date().toISOString(),problem,dataset_url:`https://huggingface.co/datasets/SakanaAI/ALE-Bench/resolve/main/${problem}.zip`,original_testset_evidence:'https://arxiv.org/html/2506.09050v2#A2.SS2',generator_url:`https://img.atcoder.jp/${problem}/${slug}.js`,wasm_url:`https://img.atcoder.jp/${problem}/${slug}_bg.wasm`,js_sha256:hash(fs.readFileSync(js)),wasm_sha256:hash(fs.readFileSync(wasm)),seed_file_sha256:hash(fs.readFileSync(seedFile)),bundled_verification:checks,cases};
  fs.writeFileSync(path.join(destination,'provenance.json'),JSON.stringify(manifest,null,2)+'\n');
  console.log(JSON.stringify({problem,generated:cases.length,destination,bundled_verification:true}));
}
