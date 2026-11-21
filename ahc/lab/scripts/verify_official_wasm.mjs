#!/usr/bin/env node
// Independently rescore completed output files using unmodified official Wasm.
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import {fileURLToPath,pathToFileURL} from 'node:url';
const root=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'..');
const experiment=path.resolve(process.argv[2]||path.join(root,'results/random_holdout/main'));
const rows=fs.readFileSync(path.join(experiment,'runs.jsonl'),'utf8').trim().split('\n').map(JSON.parse);
const manifest=JSON.parse(fs.readFileSync(path.join(experiment,'manifest.json')));
if(rows.length!==manifest.expected_runs)throw new Error('Only completed experiments may be verified.');
const slugs={ahc028:'fWRno7xB',ahc042:'cnhLtdRT',ahc051:'jdd9gfQC'};
const modules={};const sources={};const hash=b=>crypto.createHash('sha256').update(b).digest('hex');
for(const p of new Set(rows.map(r=>r.problem))){
  const slug=slugs[p];const js=path.join(root,`.research/random_holdout/${slug}.mjs`);const wasm=path.join(root,`.research/random_holdout/${slug}_bg.wasm`);
  const m=await import(pathToFileURL(js));const bytes=fs.readFileSync(wasm);m.initSync(p==='ahc051'?{module:bytes}:bytes);modules[p]=m;
  sources[p]={js_url:`https://img.atcoder.jp/${p}/${slug}.js`,wasm_url:`https://img.atcoder.jp/${p}/${slug}_bg.wasm`,js_sha256:hash(fs.readFileSync(js)),wasm_sha256:hash(bytes)};
}
const checks=[];
for(const row of rows){
  const m=modules[row.problem];const input=fs.readFileSync(path.join(root,row.input_path),'utf8');const output=fs.readFileSync(path.join(experiment,row.output_path),'utf8');
  let ret,option,io;
  if(row.problem==='ahc028'){
    option=new m.VisOption('walk',0);io=m.parse_io(input,output);ret=m.compute_score(io,m.get_max_turn(io),option);
  }else{
    option=new m.VisOption(false);ret=m.vis(input,output,m.get_max_turn(input,output),option);
  }
  const check={problem:row.problem,case:row.case,method:row.method,official_score:Number(ret.score),official_error:ret.error,recorded_score:row.score};
  check.agrees=check.official_score===row.score&&check.official_error==='';checks.push(check);
  ret.free();option.free();if(io)io.free();
}
const bad=checks.filter(c=>!c.agrees);const report={created_utc:new Date().toISOString(),runs:checks.length,errors:bad.length,sources,checks};
fs.writeFileSync(path.join(experiment,'official_wasm_validation.json'),JSON.stringify(report,null,2)+'\n');
console.log(JSON.stringify({runs:checks.length,errors:bad.length,examples:bad.slice(0,3)}));
if(bad.length)process.exitCode=1;
