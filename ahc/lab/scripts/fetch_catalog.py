#!/usr/bin/env python3
"""Fetch official metadata for AHC001--074. Standard library only.

Raw source pages are optional local cache files, never included in catalog.json.
Classification is separate and explicitly marked as human inference.
"""
from __future__ import annotations

import argparse
import concurrent.futures
import csv
import hashlib
import html
from html.parser import HTMLParser
import json
from pathlib import Path
import re
import time
from datetime import datetime, timezone
from urllib.request import Request, urlopen
from urllib.parse import urljoin
from urllib.error import HTTPError


class PageParser(HTMLParser):
    def __init__(self):
        super().__init__()
        self.text = []
        self.links = []
    def handle_data(self, data):
        if data.strip():
            self.text.append(data.strip())
    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if tag == 'a' and 'href' in attrs:
            self.links.append(attrs['href'])


def fetch_one(number, cache, retries):
    contest = f'ahc{number:03d}'
    url = f'https://atcoder.jp/contests/{contest}/tasks/{contest}_a?lang=en'
    record = {'contest_id': contest, 'number': number, 'task_url': url,
              'fetch_status': 'unverified', 'title': None, 'time_limit_seconds': None,
              'memory_limit_mib': None, 'tool_urls': [], 'seed_urls': []}
    cache_file = cache / f'{contest}.html' if cache else None
    for attempt in range(retries+1):
        try:
            if cache_file and cache_file.exists():
                data = cache_file.read_bytes()
            else:
                request = Request(url, headers={'User-Agent': 'AHC-research-catalog/0.1 (metadata only)'})
                try:
                    with urlopen(request, timeout=30) as response:
                        data = response.read()
                        if response.status != 200:
                            raise RuntimeError(f'HTTP {response.status}')
                except HTTPError as exc:
                    if exc.code != 404:
                        raise
                    # Sponsored tasks sometimes keep a sponsor-specific id.
                    index_url = f'https://atcoder.jp/contests/{contest}/tasks?lang=en'
                    with urlopen(index_url, timeout=30) as response:
                        index_source = response.read().decode('utf-8')
                    candidates = re.findall(r'href="(/contests/'+contest+r'/tasks/[^"?]+)"',index_source)
                    candidates = [x for x in candidates if not x.endswith('/tasks_print') and not x.endswith('_final')]
                    if not candidates:
                        raise ValueError('No main task link found in task index')
                    url = 'https://atcoder.jp'+candidates[0]+'?lang=en'
                    record['task_url'] = url
                    with urlopen(url, timeout=30) as response:
                        data = response.read()
                if cache_file:
                    cache_file.write_bytes(data)
            source = data.decode('utf-8')
            canonical_match = re.search(r'<meta property="og:url" content="([^"]+)"',source)
            if canonical_match and '/tasks/' in canonical_match.group(1):
                record['task_url'] = html.unescape(canonical_match.group(1))
            parser = PageParser()
            parser.feed(source)
            text = '\n'.join(parser.text)
            title_match = re.search(r'<title>(.*?)</title>', source, re.S)
            title = html.unescape(title_match.group(1)).strip() if title_match else None
            if not title or not title.startswith('A - '):
                raise ValueError(f'Unexpected task title: {title!r}')
            time_match = re.search(r'Time Limit:\s*([\d.]+)\s*(msec|sec)', text)
            memory_match = re.search(r'Memory Limit:\s*(\d+)\s*MiB', text)
            record.update(fetch_status='verified', title=title[4:],
                          fetched_at_utc=datetime.now(timezone.utc).isoformat(),
                          source_sha256=hashlib.sha256(data).hexdigest(),
                          time_limit_seconds=(float(time_match.group(1)) / (1000 if time_match.group(2)=='msec' else 1)) if time_match else None,
                          memory_limit_mib=int(memory_match.group(1)) if memory_match else None)
            links = list(dict.fromkeys(urljoin(url, x) for x in parser.links))
            record['tool_urls'] = [u for u in links if re.search(r'\.(zip|tar\.gz|tgz)(?:[?#]|$)',u) and 'img.atcoder.jp/' in u and not re.search(r'/seeds[^/]*\.',u)]
            record['seed_urls'] = [u for u in links if 'img.atcoder.jp/' in u and re.search(r'/seeds[^/]*\.(txt|zip)(?:[?#]|$)',u)]
            record['interactive_text_marker'] = bool(re.search(r'\b(interactive|reactive)\b|インタラクティブ|対話型', text, re.I))
            record['classification_status'] = 'unclassified'
            return record
        except Exception as exc:
            record['error'] = f'{type(exc).__name__}: {exc}'
            if attempt < retries:
                time.sleep(min(2**attempt, 4))
    return record


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--output-dir', type=Path, default=Path(__file__).resolve().parents[1]/'catalog')
    p.add_argument('--cache-dir', type=Path)
    p.add_argument('--workers', type=int, default=4)
    p.add_argument('--first', type=int, default=1)
    p.add_argument('--last', type=int, default=74)
    p.add_argument('--retries', type=int, default=1)
    args = p.parse_args()
    args.output_dir.mkdir(parents=True, exist_ok=True)
    if args.cache_dir:
        args.cache_dir.mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.workers) as pool:
        futures = {pool.submit(fetch_one,n,args.cache_dir,args.retries):n for n in range(args.first,args.last+1)}
        records = []
        for future in concurrent.futures.as_completed(futures):
            record = future.result()
            records.append(record)
            print(f"{record['contest_id']} {record['fetch_status']}: {record.get('title') or record.get('error')}",flush=True)
    records.sort(key=lambda r:r['number'])
    annotations_file = args.output_dir/'classifications.json'
    if annotations_file.exists():
        annotations = json.loads(annotations_file.read_text())
        for record in records:
            if record['contest_id'] in annotations and record['fetch_status']=='verified':
                record.update(annotations[record['contest_id']])
    result = {'schema_version':1, 'scope':f'AHC{args.first:03d}--AHC{args.last:03d}',
              'generated_at_utc':datetime.now(timezone.utc).isoformat(),
              'classification_note':'Families and online/offline labels are research annotations, not official AtCoder taxonomy. Consult task_url for rules.',
              'contests':records}
    (args.output_dir/'catalog.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
    columns = ['contest_id','title','task_url','time_limit_seconds','memory_limit_mib','fetch_status','interaction','family','classification_status','tool_urls','seed_urls']
    with (args.output_dir/'catalog.csv').open('w',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=columns,extrasaction='ignore')
        writer.writeheader()
        for record in records:
            row=dict(record)
            row['tool_urls']=' | '.join(row['tool_urls'])
            row['seed_urls']=' | '.join(row['seed_urls'])
            writer.writerow(row)
    print(json.dumps({'total':len(records),'verified':sum(r['fetch_status']=='verified' for r in records),'with_tools':sum(bool(r['tool_urls']) for r in records)}))


if __name__=='__main__':
    main()
