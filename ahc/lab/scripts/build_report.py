#!/usr/bin/env python3
"""Build a five-page Japanese PDF from validated benchmark artifacts.

Requires reportlab and Pillow. No benchmark is run or changed by this script.
Generate a draft with --summary results/preflight/summary.json --draft.
"""
from __future__ import annotations
import argparse
from collections import defaultdict
from datetime import datetime
import hashlib
import json
import math
from pathlib import Path
import statistics
from xml.sax.saxutils import escape

from PIL import Image as PILImage
from reportlab.lib import colors
from reportlab.lib.enums import TA_LEFT, TA_CENTER, TA_RIGHT
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.cidfonts import UnicodeCIDFont
from reportlab.platypus import (SimpleDocTemplate, Paragraph, Spacer, Table,
                               TableStyle, PageBreak, Image, KeepTogether)

ROOT=Path(__file__).resolve().parents[1]
FONT='HeiseiKakuGo-W5'
NAVY=colors.HexColor('#14283D'); TEAL=colors.HexColor('#16877D')
GRAY=colors.HexColor('#526477'); PALE=colors.HexColor('#EEF5F7')
RULE=colors.HexColor('#D7E1E8')
PAGE_W,PAGE_H=A4; MARGIN=42; CONTENT=PAGE_W-2*MARGIN


def read_json(path):
    return json.loads(path.read_text())


def read_jsonl(path):
    return [json.loads(line) for line in path.read_text().splitlines() if line.strip()]


def num(value,digits=0):
    return f'{value:,.{digits}f}'


def gain(value):
    if value is None:return '-'
    digits=max(2,min(6,1-int(math.floor(math.log10(abs(value)))))) if value else 2
    return f'{value:+.{digits}f}%'


def average(rows,key):
    values=[float(r[key]) for r in rows if r.get(key) is not None]
    return statistics.mean(values) if values else None


def load_supplements(root,draft):
    result={}
    path=root/'results/milp/runs.jsonl'
    if path.exists():
        rows=read_jsonl(path)
        if any(not r.get('valid') for r in rows):raise ValueError('Invalid MILP output in supplemental experiment')
        result['milp']=rows
    path=root/'results/highspy/runs.jsonl'
    if path.exists():
        rows=read_jsonl(path)
        manifest_path=path.parent/'manifest.json'
        complete=True
        if manifest_path.exists():
            manifest=read_json(manifest_path)
            expected=2*sum(manifest['cases'] if budget==min(manifest['budgets']) else min(manifest['cases'],manifest['long_cases']) for budget in manifest['budgets'])
            complete=len(rows)==expected
        if not complete:
            if not draft:raise ValueError('HiGHS supplement is incomplete; wait for all paired runs')
        else:
            if any(not r.get('valid') for r in rows):raise ValueError('Invalid highspy output')
            pairs=defaultdict(list)
            for row in rows:pairs[row['case'],row['solver_budget_seconds']].append(row)
            for key,pair in pairs.items():
                if len(pair)!=2 or len({r['warm_start_requested'] for r in pair})!=2:
                    raise ValueError(f'Unpaired cold/warm experiment: {key}')
                if len({r['candidate_pool_sha256'] for r in pair})!=1:
                    raise ValueError(f'Different candidate pools: {key}')
            result['highspy']=rows
    path=root/'docs/ahc074-results.json'
    if path.exists():
        online=read_json(path)
        if any(not r.get('valid') for r in online.get('records',[])):
            raise ValueError('Invalid AHC074 transcript')
        result['online']=online
    return result


def styles():
    return {
        'title':ParagraphStyle('title',fontName=FONT,fontSize=23,leading=31,textColor=NAVY,wordWrap='CJK',spaceAfter=9),
        'subtitle':ParagraphStyle('subtitle',fontName=FONT,fontSize=11,leading=17,textColor=GRAY,wordWrap='CJK',spaceAfter=14),
        'h1':ParagraphStyle('h1',fontName=FONT,fontSize=17,leading=24,textColor=NAVY,wordWrap='CJK',spaceAfter=12),
        'h2':ParagraphStyle('h2',fontName=FONT,fontSize=11.5,leading=17,textColor=TEAL,wordWrap='CJK',spaceBefore=12,spaceAfter=6),
        'body':ParagraphStyle('body',fontName=FONT,fontSize=9.2,leading=15,textColor=NAVY,wordWrap='CJK',spaceAfter=7),
        'small':ParagraphStyle('small',fontName=FONT,fontSize=7.9,leading=12,textColor=GRAY,wordWrap='CJK',spaceAfter=5),
        'tiny':ParagraphStyle('tiny',fontName=FONT,fontSize=6.9,leading=10,textColor=GRAY,wordWrap='CJK',spaceAfter=4),
        'cell':ParagraphStyle('cell',fontName=FONT,fontSize=8.1,leading=12,textColor=NAVY,wordWrap='CJK'),
        'head':ParagraphStyle('head',fontName=FONT,fontSize=8.1,leading=12,textColor=colors.white,wordWrap='CJK'),
        'code':ParagraphStyle('code',fontName='Courier',fontSize=7.5,leading=11,textColor=NAVY,spaceAfter=7),
    }


def p(text,style,raw=False):
    return Paragraph(text if raw else escape(str(text)).replace('\n','<br/>'),style)


def table(rows,widths,sty,small=False):
    cells=[]
    for i,row in enumerate(rows):
        cells.append([p(v,sty['head'] if i==0 else sty['cell']) for v in row])
    t=Table(cells,colWidths=widths,repeatRows=1,hAlign='LEFT')
    t.setStyle(TableStyle([
        ('BACKGROUND',(0,0),(-1,0),NAVY),('VALIGN',(0,0),(-1,-1),'TOP'),
        ('LEFTPADDING',(0,0),(-1,-1),7),('RIGHTPADDING',(0,0),(-1,-1),7),
        ('TOPPADDING',(0,0),(-1,-1),6 if not small else 4),
        ('BOTTOMPADDING',(0,0),(-1,-1),6 if not small else 4),
        ('ROWBACKGROUNDS',(0,1),(-1,-1),[colors.white,colors.HexColor('#F4F7FA')]),
        ('LINEBELOW',(0,0),(-1,0),.5,NAVY),('LINEBELOW',(0,1),(-1,-1),.35,RULE),
    ]))
    return t


def callout(text,sty):
    t=Table([[p(text,sty['body'])]],colWidths=[CONTENT],hAlign='LEFT')
    t.setStyle(TableStyle([('BACKGROUND',(0,0),(-1,-1),PALE),('BOX',(0,0),(-1,-1),.5,RULE),
                          ('LEFTPADDING',(0,0),(-1,-1),12),('RIGHTPADDING',(0,0),(-1,-1),12),
                          ('TOPPADDING',(0,0),(-1,-1),10),('BOTTOMPADDING',(0,0),(-1,-1),7)]))
    return t


def page_decor(canvas,doc,draft):
    canvas.saveState()
    canvas.setFillColor(TEAL);canvas.rect(MARGIN,PAGE_H-25,CONTENT,3,fill=1,stroke=0)
    canvas.setFont('Helvetica',8);canvas.setFillColor(GRAY)
    canvas.drawString(MARGIN,PAGE_H-38,'AHC-LAB / GENERIC SEARCH EXPERIMENT')
    if draft:
        canvas.setFillColor(colors.HexColor('#B24A35'));canvas.drawRightString(PAGE_W-MARGIN,PAGE_H-38,'DRAFT - LAYOUT REVIEW')
    canvas.setStrokeColor(RULE);canvas.line(MARGIN,35,PAGE_W-MARGIN,35)
    canvas.setFont(FONT,7);canvas.setFillColor(GRAY)
    canvas.drawString(MARGIN,23,'2026-11-21  |  ソース・入力・生ログを同梱')
    canvas.drawRightString(PAGE_W-MARGIN,23,f'{doc.page} / 5')
    canvas.restoreState()


def report(summary,root,supplements,plot_path,draft):
    sty=styles(); story=[]; groups=summary['problems']
    main_rows=summary['validation']['run_count']
    official_inputs=sum(1 for folder in [root/'data',root/'corpus-samples'] for _ in folder.rglob('*.txt'))
    ncontest=summary['unique_contest_count']; nrepr=summary['representation_count']
    reference_group=next(iter(groups.values())); ncases=reference_group['case_count']; nseeds=reference_group['solver_seed_count']
    manifest_path=Path(summary['run_directory'])/'manifest.json'
    manifest=read_json(manifest_path) if manifest_path.exists() else {}
    seconds=manifest.get('seconds'); method_order=['hc','sa','adaptive','portfolio']
    caption='本実験' if not draft else 'レイアウト確認用 (データ出所は末尾を参照)'

    # PAGE 1
    story += [p('AHC を共通ソルバーで解く',sty['title']),
              p('「ルールを書けば、あとは探索に任せられるか」\n実装・検証レポート / '+caption,sty['subtitle'])]
    story.append(callout('問題固有の表現・初期解・採点を用意すれば、同じ探索エンジンを複数の AHC に接続できる。今回の結果はこの構成の実用性を支持する。一方、採点ルールだけから強い解き方が自動で得られることまでは示していない。',sty))
    story += [p('実施した範囲',sty['h2']),
              table([['項目','確認できた範囲'],
                     ['公式問題の調査','AHC001-074 の 74 問。offline 56 問、online 10 問、隠れた情報の推定を伴う対話型 8 問という研究上の分類。'],
                     ['取得した入力',f'公式ツール同梱の入力 {official_inputs:,} 件。取得済みであることと、ソルバーを実装済みであることは区別する。'],
                     ['共通探索の主比較',f'{ncontest} 問・{nrepr} 表現、各 {ncases} 入力 × {nseeds} 探索シード。合計 {main_rows:,} 実行。'],
                     ['AHC074','別枠の因果的なルール方策比較。共通探索による最適化としては数えない。']],
                    [105,CONTENT-105],sty,small=True)]
    story.append(p('正式スコアの平均と、同じ初期解からの改善率',sty['h2']))
    rows=[['問題 / 表現','初期平均','HC','SA','Adaptive','Portfolio']]
    for problem,group in groups.items():
        label=problem.replace('ahc','').replace('_order','-order')
        baseline=group['methods']['baseline']['mean_score']
        row=[label,num(baseline)]
        for method in method_order:
            stat=group['methods'].get(method)
            row.append(gain(stat['comparisons']['baseline']['gain_percent']) if stat else '-')
        rows.append(row)
    story.append(table(rows,[70,105,73,73,83,CONTENT-404],sty,small=True))
    story.append(p(f'条件: 探索予算 {seconds:g} 秒 / worker {manifest.get("workers","不明")}。HC=山登り、SA=焼きなまし。改善率は問題ごとの平均スコアの比。異なる問題の生スコアは平均しない。004-order は同じ AHC004 の別表現。出所: D1。' if seconds is not None else '予算・実行条件は D1 の manifest を参照。改善率は問題ごとの平均スコアの比。004-order は同じ AHC004 の別表現。',sty['small']))
    story.append(p('74 問すべての実装・探索は完了していない。AtCoder への提出、順位の推定、既存上位解法との比較、全問題の最適性証明も行っていない。',sty['small']))
    story.append(PageBreak())

    # PAGE 2
    story += [p('問題によって、有効な探索が変わる',sty['h1']),
              p('点は同じ初期解に対する平均スコア改善率、線は入力ケース単位のペア・ブートストラップ区間。改善幅が大きく異なるため、各パネルの横軸は別の範囲を使う。',sty['body'])]
    if not plot_path.exists():raise FileNotFoundError(plot_path)
    with PILImage.open(plot_path) as image: iw,ih=image.size
    width=CONTENT; height=width*ih/iw
    if height>610:height=610;width=height*iw/ih
    story.append(Image(str(plot_path),width=width,height=height,hAlign='CENTER'))
    story += [Spacer(1,8),p('各入力の探索シードを先に平均し、その入力を再標本化する。95% 区間は点ごとの記述的な区間で、多重比較・開発中の調整・別問題への汎化を保証するものではない。正式スコア改善率は、距離や操作数の改善率とは異なる。出所: D1、docs/statistics.md。',sty['small']),PageBreak()]

    # PAGE 3
    story += [p('共通化した部分と、残った問題知識',sty['h1']),
              p('エンジンは整数・カテゴリ・順列の型に基づいて変異を作り、受理、温度、再開、探索予算を管理する。問題 ID による探索の分岐は持たず、アダプター側が次の契約を実装する。',sty['body']),
              table([['API','アダプターの役割'],['schema()','変数の型・範囲・順列などの構造を宣言'],['initial(rng)','合法な初期解をルールで構築'],['evaluate(x)','合法性、探索用の効用、正式スコアを返す'],['write_solution(x)','提出形式の出力へ変換']], [130,CONTENT-130],sty,small=True),
              p('今回の表現が持つ制約',sty['h2'])]
    representations=[['問題','探索するもの','持ち込んだ知識・制約'],
        ['001','長方形の整数境界','自社の希望点を含む表現。一般の合法解全体とは異なる。'],
        ['004','400 個の盤面文字','合法な盤面全体を表せるが、長い単語では探索の台地が大きい。'],
        ['004\norder','単語を処理する順列','毎回貪欲に盤面を再構築。そのデコーダーが生成する盤面に限る。'],
        ['006','注文集合とイベント順列','最初を受取、次を配送と解釈し、順序制約を満たす。'],
        ['009','200 個の方向指示','既知の確率過程を厳密に評価。1 回の評価が比較的重い。'],
        ['012','水平・垂直の切断線','一般の斜め線は探索しない。'],
        ['041','頂点の処理順列','深い既存隣接点への貪欲な接続。森の形を直接全探索しない。'],
        ['073','魔法陣の初期位置と選択','各目的地間で高々 1 回のテレポートに制限。']]
    story.append(table(representations,[43,145,CONTENT-188],sty,small=True))
    story += [p('AHC004: ルールの順序を最適化する代償',sty['h2'])]
    ablation=summary.get('representation_ablation')
    if ablation:
        same=ablation['same_initial_board_assertion']
        story.append(p(f'初期盤面そのものの一致を {same["checked_baseline_pairs"]} ペアで確認した。下表は同じ時間予算での order 表現と直接盤面表現の比較。評価回数も示す。',sty['body']))
        rows=[['手法','order / 直接の得点差','直接: 平均評価回数','order: 平均評価回数']]
        for method in method_order:
            if method not in ablation['methods']:continue
            cmp=ablation['methods'][method]
            rows.append([method,gain(cmp['gain_percent']),num(groups['ahc004']['methods'][method]['mean_evaluations']),num(groups['ahc004_order']['methods'][method]['mean_evaluations'])])
        story.append(table(rows,[77,140,145,CONTENT-362],sty,small=True))
    else:story.append(p('この実験には同一入力での表現アブレーションが含まれていない。',sty['body']))
    story.append(p('L0=型・採点・合法性のみ、L1=表現・合法解デコーダー・初期解も提供、L2=専用近傍や差分評価まで提供、という区別では今回の中心は L1。デコーダーの工夫を「汎用ソルバーが自動発見した」とは扱わない。出所: D1、adapters/、docs/*。',sty['small']))
    story.append(PageBreak())

    # PAGE 4
    story += [p('数理最適化と対話問題は、別の契約が必要',sty['h1']),
              p('AHC001: 有限候補から長方形を選ぶ MILP',sty['h2']),
              p('各広告の候補長方形に 0/1 変数を置き、各広告から 1 個を選ぶ。重なる候補の同時選択を禁止し、満足度の合計を最大化する。これは候補集合内の数理モデルであり、全整数長方形のモデルではない。[1][9]',sty['body']),
              p('sum(z[c] for c in C[i]) = 1\nz[a] + z[b] <= 1  (overlapping candidates)',sty['code'])]
    milp=supplements.get('milp',[])
    if milp:
        improved=sum(r['score']>r['initial_score'] for r in milp)
        story.append(table([['SciPy / HiGHS の初回診断','記録値'],
                            ['入力数 / 初期解を改善',f'{len(milp)} / {improved}'],
                            ['平均返却スコア',num(average(milp,'score'),2)],
                            ['平均 構築 / solve / 記録総時間',f'{average(milp,"construction_seconds"):.3f} / {average(milp,"solver_seconds"):.3f} / {average(milp,"total_seconds"):.3f} 秒']],
                           [230,CONTENT-230],sty,small=True))
        story.append(p('初回実験では既知の初期解を外側に保持したが、MIP start としてソルバーへ渡していない。returned=baseline は「内部で実行可能解がなかった」という意味ではない。1 秒はソルバー設定で、構築・import・プロセス起動を含む 1 秒比較ではない。出所: D2。',sty['small']))
    highspy=supplements.get('highspy',[])
    if highspy:
        story.append(p('同一バックエンドによる cold / warm の追加診断',sty['h2']))
        versions=sorted({str(r.get('highs_version','未記録')) for r in highspy})
        threads=sorted({str(r.get('threads','未記録')) for r in highspy})
        rows=[['予算','開始','件数','平均得点改善','改善件数','平均プロセス秒']]
        grouped=defaultdict(list)
        for row in highspy:grouped[row['solver_budget_seconds'],bool(row['warm_start_requested'])].append(row)
        for (budget,warm),items in sorted(grouped.items()):
            percent=100*(average(items,'score')/average(items,'initial_score')-1)
            rows.append([f'{budget:g}s','warm' if warm else 'cold',str(len(items)),gain(percent),str(sum(r['score']>r['initial_score'] for r in items)),f'{average(items,"process_wall_seconds"):.3f}'])
        story.append(table(rows,[45,55,44,105,67,CONTENT-316],sty,small=True))
        story.append(p('追加実験は highspy / HiGHS '+', '.join(versions)+'、'+', '.join(threads)+' thread。初回の SciPy 経由実験とは API・バックエンド条件を揃えた比較ではないため、開始解投入の効果はこの表内の cold / warm ペアで判断する。各ペアの候補集合ハッシュを照合した。確認済み入力への追加診断であり、最適性・gap は有限候補モデルの範囲に限る。出所: D3。',sty['small']))
    else:
        story.append(p('同じ HiGHS API・版で cold と warm を比較する追加実験は、この PDF の生成時点では未集計。既存の cold 結果だけで数理最適化全般の有効性を否定しない。',sty['small']))
    online=supplements.get('online')
    if online:
        story.append(p('AHC074: 未来の注文を見せずに方策を比較',sty['h2']))
        rows=[['ルール方策','入力数','平均コスト','平均誤り数','平均操作数']]
        for method,item in online['methods'].items():
            rows.append([method,str(item['cases']),num(item['mean_score'],1),num(item['mean_mistakes'],1),num(item['mean_operations'],1)])
        story.append(table(rows,[100,60,110,100,CONTENT-370],sty,small=True))
        count=len(online.get('records',[]))
        story.append(p(f'{count} 件の対話記録を独立に再生し、合法性を確認した。コストは小さいほどよい。シート設計後に注文を 1 個ずつ渡す因果的 API を使う。これは専用のルール方策の比較であり、共通探索の成績には加えない。[8] 出所: D4。',sty['small']))
    story.append(PageBreak())

    # PAGE 5
    story += [p('再現できる形で、次の問題へ広げる',sty['h1']),
              p('実行と検証',sty['h2']),
              p('各問題の出力を別実装の Python 採点器で検査し、C++ の正式スコアと照合した。内部一致と合法性の検証であり、公式 Rust テスターを実行した、AtCoder で AC を得た、という主張ではない。入力とコードのハッシュ、探索シード、予算、評価回数、全出力を記録している。',sty['body'])]
    all_methods=[s for g in groups.values() for s in g['methods'].values()]
    strict=sum(s['solver_budget_overrun_count'] for s in all_methods)
    material=sum(s['solver_budget_material_overrun_count'] for s in all_methods)
    max_excess=max(s['max_solver_budget_overrun_seconds'] for s in all_methods)
    story.append(p(f'主比較の不正出力は {summary["validation"]["invalid_run_count"]} 件。探索時計の厳密な予算超過は {strict} 件、max(10 ms, 予算の 1%) を超えるものは {material} 件、最大超過は {max_excess*1000:.3f} ms。超過した行を除外して平均を良くしてはいない。',sty['small']))
    story.append(p('python3 scripts/benchmark.py --help\npython3 scripts/summarize.py results/main\npython3 scripts/build_report.py --output report.pdf',sty['code']))
    story += [p('次に確かめたいこと',sty['h2']),
              p('1. エンジンを固定したまま未実装問題を追加し、問題単位の転用性能を測る。単に同じ問題の入力シードを増やす評価と分ける。\n2. L0 / L1 / L2 を分け、得点だけでなくアダプターの記述量・実装時間・評価単価を測る。\n3. MILP には既知解を渡し、問題全体ではなく一部を解き直す大近傍探索を検証する。オンライン問題では予測・観測・行動の API を別に設ける。',sty['body']),
              p('データの参照先',sty['h2'])]
    datarefs=[
        'D0: docs/experiment-results.md (結果の本文・補助実験の解釈)',
        'D1: results/main/runs.jsonl / summary.json / manifest.json',
        'D1 補足: results/main/source_snapshot/ / source_audit.json (実験時点のソースと照合)',
        'D2: results/milp/runs.jsonl / docs/milp-review.md',
        'D3: results/highspy/runs.jsonl / manifest.json (存在する場合)',
        'D4: docs/ahc074-results.json / docs/ahc074.md',
        'D5: catalog/catalog.json / corpus-samples/manifest.json / data/*/provenance.json',
    ]
    if draft:datarefs[1]='D1 (この下書き): '+str(Path(summary['run_directory']).relative_to(root))+'/summary.json'
    for ref in datarefs:story.append(p(ref,sty['tiny']))
    story.append(p('公式ルールとソルバー資料',sty['h2']))
    sources=[
        ('1','AHC001 / AtCoder Ad','https://atcoder.jp/contests/ahc001/tasks/ahc001_a'),
        ('2','AHC004 / Alien\'s Genome Assembly','https://atcoder.jp/contests/ahc004/tasks/ahc004_a'),
        ('3','AHC006 / Food Delivery','https://atcoder.jp/contests/ahc006/tasks/ahc006_a'),
        ('4','AHC009 / Robust Memory of Commuting Routes','https://atcoder.jp/contests/ahc009/tasks/ahc009_a'),
        ('5','AHC012 / AtCoder 10th Anniversary','https://atcoder.jp/contests/ahc012/tasks/ahc012_a'),
        ('6','AHC041 / Christmas Tree Cutting','https://atcoder.jp/contests/ahc041/tasks/ahc041_a'),
        ('7','AHC073 / Circles of Inversion','https://atcoder.jp/contests/ahc073/tasks/ahc073_a'),
        ('8','AHC074 / Layered Barcode Display','https://atcoder.jp/contests/ahc074/tasks/ahc074_a'),
        ('9','SciPy milp','https://docs.scipy.org/doc/scipy/reference/generated/scipy.optimize.milp.html'),
        ('10','HiGHS: MIP starts','https://ergo-code.github.io/HiGHS/stable/guide/further/#MIP'),
    ]
    for number,title,url in sources:
        story.append(p(f'[{number}] {title}<br/><link href="{url}" color="#16877D">{url}</link>',sty['tiny'],raw=True))
    return story


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root',type=Path,default=ROOT)
    parser.add_argument('--summary',type=Path,default=ROOT/'results/main/summary.json')
    parser.add_argument('--plot',type=Path)
    parser.add_argument('--output',type=Path,default=ROOT/'output/pdf/ahc-generic-solver-report.pdf')
    parser.add_argument('--draft',action='store_true')
    args=parser.parse_args();args.root=args.root.resolve();args.summary=args.summary.resolve()
    summary=read_json(args.summary)
    if summary.get('status')!='ok' or summary['validation']['errors']:
        raise ValueError('Report requires a successfully validated summary')
    plot=args.plot or args.summary.parent/'comparison.png'
    pdfmetrics.registerFont(UnicodeCIDFont(FONT))
    supplements=load_supplements(args.root,args.draft)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    doc=SimpleDocTemplate(str(args.output),pagesize=A4,rightMargin=MARGIN,leftMargin=MARGIN,
                          topMargin=58,bottomMargin=48,title='AHC を共通ソルバーで解く',
                          author='AHC-LAB',subject='Generic optimization engine: implementation and measured validation')
    story=report(summary,args.root,supplements,plot,args.draft)
    decorate=lambda canvas,document:page_decor(canvas,document,args.draft)
    doc.build(story,onFirstPage=decorate,onLaterPages=decorate)
    from pypdf import PdfReader
    count=len(PdfReader(args.output).pages)
    if count!=5:
        raise RuntimeError(f'Layout overflow: expected 5 pages, generated {count}. Inspect draft before delivery.')
    print(json.dumps({'pdf':str(args.output.resolve()),'pages':count,'draft':args.draft,
                      'bytes':args.output.stat().st_size,
                      'sha256':hashlib.sha256(args.output.read_bytes()).hexdigest()}))


if __name__=='__main__':main()
