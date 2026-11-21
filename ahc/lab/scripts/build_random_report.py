#!/usr/bin/env python3
"""Build the three-page Japanese report for the frozen random holdout study.

Reads only a completed summary produced by analyze_random_holdout.py. It never
runs, modifies, or tunes a solver. Generate/render after timed runs have ended.
"""
from __future__ import annotations

import argparse
from datetime import datetime
import hashlib
import json
import math
from pathlib import Path
import random
from xml.sax.saxutils import escape

from reportlab.lib import colors
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.cidfonts import UnicodeCIDFont
from reportlab.platypus import (
    PageBreak, Paragraph, SimpleDocTemplate, Spacer, Table, TableStyle,
)

ROOT = Path(__file__).resolve().parents[1]
FONT = "HeiseiKakuGo-W5"
NAVY = colors.HexColor("#14283D")
TEAL = colors.HexColor("#16877D")
GRAY = colors.HexColor("#526477")
PALE = colors.HexColor("#EEF5F7")
RULE = colors.HexColor("#D7E1E8")
PAGE_W, PAGE_H = A4
MARGIN = 42
CONTENT = PAGE_W - 2 * MARGIN


def styles():
    result = {}
    specifications = {
        "title": (22, 30, NAVY, 8),
        "subtitle": (10.5, 17, GRAY, 12),
        "h1": (17, 24, NAVY, 11),
        "h2": (11.2, 17, TEAL, 6),
        "body": (9.0, 14.5, NAVY, 7),
        "small": (7.8, 12, GRAY, 5),
        "tiny": (6.9, 10.5, GRAY, 4),
        "cell": (8.0, 12, NAVY, 0),
        "head": (8.0, 12, colors.white, 0),
    }
    for name, (size, leading, color, after) in specifications.items():
        result[name] = ParagraphStyle(
            name, fontName=FONT, fontSize=size, leading=leading,
            textColor=color, wordWrap="CJK", spaceAfter=after,
            spaceBefore=9 if name == "h2" else 0,
            keepWithNext=name in {"title", "h1", "h2"},
        )
    result["code"] = ParagraphStyle(
        "code", fontName="Courier", fontSize=7.4, leading=11,
        textColor=NAVY, spaceAfter=7,
    )
    return result


def p(value, style):
    return Paragraph(escape(str(value)).replace("\n", "<br/>"), style)


def table(rows, widths, sty, compact=False):
    cells = [
        [p(value, sty["head"] if index == 0 else sty["cell"]) for value in row]
        for index, row in enumerate(rows)
    ]
    item = Table(cells, colWidths=widths, hAlign="LEFT", repeatRows=1)
    item.setStyle(TableStyle([
        ("BACKGROUND", (0, 0), (-1, 0), NAVY),
        ("VALIGN", (0, 0), (-1, -1), "TOP"),
        ("LEFTPADDING", (0, 0), (-1, -1), 7),
        ("RIGHTPADDING", (0, 0), (-1, -1), 7),
        ("TOPPADDING", (0, 0), (-1, -1), 4 if compact else 6),
        ("BOTTOMPADDING", (0, 0), (-1, -1), 4 if compact else 6),
        ("ROWBACKGROUNDS", (0, 1), (-1, -1), [colors.white, colors.HexColor("#F4F7FA")]),
        ("LINEBELOW", (0, 0), (-1, 0), 0.5, NAVY),
        ("LINEBELOW", (0, 1), (-1, -1), 0.35, RULE),
    ]))
    return item


def callout(text, sty):
    item = Table([[p(text, sty["body"])]], colWidths=[CONTENT], hAlign="LEFT")
    item.setStyle(TableStyle([
        ("BACKGROUND", (0, 0), (-1, -1), PALE),
        ("BOX", (0, 0), (-1, -1), 0.5, RULE),
        ("LEFTPADDING", (0, 0), (-1, -1), 11),
        ("RIGHTPADDING", (0, 0), (-1, -1), 11),
        ("TOPPADDING", (0, 0), (-1, -1), 9),
        ("BOTTOMPADDING", (0, 0), (-1, -1), 6),
    ]))
    return item


def number(value, digits=0):
    return f"{value:,.{digits}f}"


def interval(values):
    # Conservative integer display of percentile endpoints for a discrete rank.
    return f"{math.floor(values[0]):,} - {math.ceil(values[1]):,}"


def duration(seconds):
    minutes, remainder = divmod(int(seconds), 60)
    return f"{minutes} 分 {remainder:02d} 秒"


def validate(summary):
    def finite(value):
        if isinstance(value, float) and not math.isfinite(value):
            raise ValueError("Nonfinite value in summary")
        if isinstance(value, dict):
            for child in value.values():
                finite(child)
        elif isinstance(value, list):
            for child in value:
                finite(child)
    finite(summary)
    if summary["status"] != "ok":
        raise ValueError("A completed successful summary is required")
    selected = summary["selection"]
    if selected["seed"] != 20261121 or len(selected["pool"]) != 66:
        raise ValueError("Unexpected selection protocol")
    if sorted(selected["selected"]) != [28, 42, 51]:
        raise ValueError("Unexpected selected problems")
    if sorted(random.Random(selected["seed"]).sample(selected["pool"], 3)) != [28, 42, 51]:
        raise ValueError("Recorded random selection does not reproduce")
    protocol = summary["protocol"]
    if (protocol["method"] != "portfolio" or protocol["seconds"] != 1.8
            or protocol["official_limit_seconds"] != 2
            or protocol["solver_seed"] != 0 or protocol["workers"] != 1
            or protocol["adapter_and_engine_tuning_after_holdout"]):
        raise ValueError("Unexpected solver protocol")
    validation = summary["validation"]
    if validation["invalid"] or not validation["engine_unchanged"]:
        raise ValueError("Invalid output or changed frozen engine")
    if validation["runs"] != 1188 or validation["official_wasm_scoring_agreements"] != 1188:
        raise ValueError("The report requires all 1,188 independently validated outputs")
    for problem in ("ahc028", "ahc042"):
        original = summary["original_contest"][problem]
        if original["comparison"] != "original150_exact_score_mapping":
            raise ValueError("Original-test score comparison is required")
        for method in ("baseline", "portfolio"):
            if original[method]["cases"] != 150:
                raise ValueError("Original-test case count differs from 150")
            if summary["local_holdout"][problem][method]["cases"] != 97:
                raise ValueError("Local holdout case count differs from 97")
    relative = summary["ahc051_system_sample"]
    if relative["cases"] != 100 or relative["system_population_cases"] != 2000:
        raise ValueError("Unexpected AHC051 case sample")
    if relative["official_rank_mismatches"]:
        raise ValueError("AHC051 historical rank reconstruction failed")
    for method in ("baseline", "portfolio"):
        if relative[method]["cases"] != 100:
            raise ValueError("AHC051 method case count mismatch")
        if relative[method]["beats_historical_case_minimum"]:
            raise ValueError("AHC051 comparison needs re-normalization")
        lo, hi = relative[method]["projected_full_rank_bootstrap95"]
        if not 1 <= lo <= hi:
            raise ValueError("Invalid bootstrap rank interval")


def pages(summary, summary_hash):
    sty = styles()
    story = []
    absolute = summary["original_contest"]
    relative = summary["ahc051_system_sample"]
    validation = summary["validation"]
    protocol = summary["protocol"]
    improved = sum(absolute[k]["score_gain_percent"] > 0 for k in absolute)
    improved += relative["relative_score_gain_percent"] > 0

    # PAGE 1: separate original-case rank mapping from subset/full-population estimates.
    story += [
        p("無作為に選んだ AHC 3 問で検証", sty["title"]),
        p("固定した汎用探索 + 100〜195 行の問題別アダプタ\n"
          "AHC028・AHC042 は本番 150 入力、AHC051 は本番から抽出した 100 入力", sty["subtitle"]),
        callout(f"今回の {improved}/3 問で、汎用探索を加えると初期ルールの評価得点が改善した。"
                "下表には得点差と到達順位を併記する。順位は保存された過去の成績との比較であり、"
                "AtCoder へ提出して得た順位ではない。", sty),
        p("AHC028 / AHC042: 本番全 150 入力の合計得点", sty["h2"]),
    ]
    rows = [["問題", "初期ルール\n合計得点", "汎用探索\n合計得点", "得点改善", "初期ルール\n順位相当", "汎用探索\n順位相当"]]
    for problem in ("ahc028", "ahc042"):
        item = absolute[problem]
        rows.append([
            problem.upper().replace("AHC", ""), number(item["baseline"]["total_score"]),
            number(item["portfolio"]["total_score"]), f"{item['score_gain_percent']:+.2f}%",
            f"{number(item['baseline']['rank'])} 位", f"{number(item['portfolio']['rank'])} 位",
        ])
    story.append(table(rows, [43, 99, 99, 66, 102, CONTENT - 409], sty))
    story += [
        Spacer(1, 5),
        p("ALE-Bench の AtCoder 提供データから本番 seed と得点・順位表を取得した。"
          "150 入力の得点を直接合計し、同点を含む保存順位へ照合する。"
          "得点の外挿や順位の線形補間は行わない。[1][2][4][5]", sty["small"]),
        p("AHC051: 部分集合の順位と、全 2,000 件の推定を区別", sty["h2"]),
    ]
    a, b = relative["baseline"], relative["portfolio"]
    rows = [
        ["指標", "初期ルール", "汎用探索"],
        ["100 件の相対得点合計", number(a["subset_relative_total"]), number(b["subset_relative_total"])],
        ["同じ 100 件だけで比較した順位", f"{number(a['subset_rank'])} 位", f"{number(b['subset_rank'])} 位"],
        ["全 2,000 件の推定相対得点", "約 " + number(a["projected_full_relative_total"]), "約 " + number(b["projected_full_relative_total"])],
        ["全 2,000 件の推定順位\n95% bootstrap 区間",
         f"{number(a['projected_full_rank'])} 位\n{interval(a['projected_full_rank_bootstrap95'])} 位",
         f"{number(b['projected_full_rank'])} 位\n{interval(b['projected_full_rank_bootstrap95'])} 位"],
    ]
    story.append(table(rows, [182, 164, CONTENT - 346], sty, compact=True))
    story += [
        Spacer(1, 5),
        p(f"100 件相対得点の改善は {relative['relative_score_gain_percent']:+.2f}%。"
          f"正しく分類される確率の平均は {a['correct_sorting_probability_mean']:.2%} から "
          f"{b['correct_sorting_probability_mean']:.2%} になった。相対得点は大きいほどよい。[3][6]", sty["body"]),
        p(f"部分集合順位は過去 {relative['reference_rows']:,} 人を同じ 100 入力だけで再採点した結果。"
          "全件推定は過去参加者平均を使ってケース難度を補正した外挿で、実測の本番順位ではない。"
          "区間はケース単位 10,000 回の対応付き bootstrap（端点は外側の整数に丸める）。"
          "CPU 差や表現の制約による不確かさはこの区間に含まれない。出所: D1。", sty["small"]),
        PageBreak(),
    ]

    # PAGE 2: preselected protocol, implementation effort, and representation limits.
    story += [p("実験手順と、探索できる解の範囲", sty["h1"])]
    rows = [
        ["項目", "事前に固定した内容"],
        ["問題の抽出", "AHC001〜074 のうち既実装 8 問を除く 66 問。Python random.Random(20261121).sample(pool, 3) で 028・042・051 を抽出。"],
        ["開発で見た入力", "各問題の公式配布 0000〜0002 の 3 入力と、小さな正当性確認用の例。評価結果に基づく表現・探索パラメータの調整は行わない。"],
        ["初期ルールと表現", "各問題で 1 つの初期構築規則と 1 つの表現を実装。問題専用の探索近傍は追加しない。"],
        ["共通探索", "既存の共通エンジンを凍結。portfolio = 山登り 20% + 焼きなまし 60% + 山登り 20%。"],
        ["実行条件", f"探索予算 {protocol['seconds']:.1f} 秒 / 公式制限 {protocol['official_limit_seconds']:g} 秒。solver seed {protocol['solver_seed']}、同時実行 {protocol['workers']}。同じ入力で初期ルールと汎用探索を比較。"],
        ["実行機・コンパイラ", "AMD EPYC 9V74 / g++ 14.2.0。AtCoder の実行環境と同一ではない。"],
    ]
    story.append(table(rows, [91, CONTENT - 91], sty, compact=True))
    story.append(p("追加実装の規模と経過時間", sty["h2"]))
    rows = [["問題", "アダプタの物理行数", "実装・開発確認の経過時間"]]
    for problem in ("ahc028", "ahc042", "ahc051"):
        item = summary["effort"][problem]
        rows.append([problem.upper(), f"{item['adapter_lines']} 行", duration(item["implementation_and_development_seconds"])])
    story.append(table(rows, [90, 164, CONTENT - 254], sty, compact=True))
    story.append(p("行数は空行・コメントを含むアダプタ本体だけの値で、独立チェッカーやテストは別。"
                   "3 問は AI ワーカーが並行して実装した。記録した経過時間は、人間の実装時間を測ったものではない。出所: D1、docs/ahc028.md・ahc042.md・ahc051.md。", sty["small"]))
    story.append(p("表現に残る問題固有の知識", sty["h2"]))
    rows = [
        ["問題", "変数と合法解を作る規則", "探索の範囲を制限する点"],
        ["AHC028", "200 単語の順列。語の重なりを再利用し、次の文字を最近傍のキーで入力する。", "入力順を探索するが、各文字の移動先選択は貪欲規則で固定。文字列全体の最適なキー経路は解かない。"],
        ["AHC042", "鬼の優先順と安全な出口方向。押し出した後で同じ回数戻す。最後の復元は省く。", "押し出し・復元の組合せに限定。駒の位置を変えたまま進める一般の操作列は表現できない。"],
        ["AHC051", "固定した平面二分木上で、処理場の割当順列と分別器の種類・向きを探索する。", "木の形は探索しない。分別器の追加、経路の合流、繰り返しの分別ネットワークは扱わない。"],
    ]
    story.append(table(rows, [65, 215, CONTENT - 280], sty, compact=True))
    story.append(p("今回渡したのは、ルールと採点に加えて、変数の表し方・合法解への変換・初期構築。"
                   "その設計が探索可能な解を決める。3 問・各 1 表現・solver seed 1 個の結果として読む。"
                   "『未実装』はこの基盤で未実装だったという意味で、モデルの学習履歴上も未知だったという保証ではない。", sty["small"]))
    story.append(PageBreak())

    # PAGE 3: validation, retained earlier batch, reproduction, and primary sources.
    story += [p("検証記録と再現方法", sty["h1"])]
    story.append(p("最初の評価 588 出力は、028・042 の未使用ローカル各 97 入力と、051 の本番から抽出した "
                   "100 入力を 2 手法で実行したもの。その後、028・042 の本番各 150 入力 × 2 手法で "
                   "600 出力を追加した。最初の結果も保存し、計 1,188 出力を検証している。", sty["body"]))
    rows = [
        ["検証項目", "集計結果"],
        ["評価出力 / 不正出力", f"{validation['runs']:,} / {validation['invalid']:,}"],
        ["独立 Python チェッカー", f"{validation['runs']:,} 出力で合法性と C++ 評価値を照合"],
        ["公式 WebAssembly 採点", f"{validation['official_wasm_scoring_agreements']:,} 出力で独立採点と一致"],
        ["ローカルのプロセス時間", f"2 秒超 {validation['local_processes_over2seconds']:,} 件 / 最大 {validation['max_process_seconds']:.3f} 秒"],
        ["ソース凍結", f"{validation['frozen_source_files']} ファイルをハッシュ照合。共通エンジンの変更なし。"],
        ["AHC051 過去順位の再構成", f"公式と照合した {relative['official_rank_matches']:,} 件で順位不一致 {relative['official_rank_mismatches']} 件"],
    ]
    story.append(table(rows, [163, CONTENT - 163], sty, compact=True))
    story += [
        Spacer(1, 4),
        p("入力・出力・ソースのハッシュと実行ログを保存した。Python 検証は実際の出力を読み、"
          "公式 WASM でも採点した。AtCoder の CPU・コンパイラ・ジャッジ環境を再現した実験ではないため、"
          "公式の AC や競技時間内の成績を主張するものではない。出所: D1・D2。", sty["small"]),
        p("保存ログから集計と PDF を再生成", sty["h2"]),
        p("python3 scripts/analyze_random_holdout.py\n"
          "python3 scripts/build_random_report.py", sty["code"]),
        p("全実行の再現手順は scripts/benchmark_random_holdout.py と "
          "scripts/benchmark_original_cases.py、公式採点は scripts/verify_official_wasm.mjs。"
          "記録済み結果を上書きしない仕様。ソルバーの凍結バイナリ・入力は実験 manifest を参照する。", sty["small"]),
        p("集計方法と保存データ", sty["h2"]),
        p("D1: results/random_holdout/summary.json（本 PDF の数値出典）\n"
          "D2: results/random_holdout/{main,original150}/ 内の runs.jsonl、manifest.json、official_wasm_validation.json\n"
          "D3: results/random_holdout/selection.json、system_sample.json、standings/ 内の元データと provenance", sty["tiny"]),
        p("AHC051 全件推定: 2000 × [抽出100件の平均(自分の相対得点 - 過去参加者のケース平均) "
          "+ 全2000件の過去参加者平均]。係数は固定の 1。bootstrap は同じケース列を両手法で再抽出し、"
          "有限母集団補正は入れていない。計算の詳細は scripts/analyze_random_holdout.py。", sty["tiny"]),
        p("一次資料", sty["h2"]),
    ]
    references = [
        "[1] AHC028 公式問題: https://atcoder.jp/contests/ahc028/tasks/ahc028_a",
        "[2] AHC042 公式問題: https://atcoder.jp/contests/ahc042/tasks/ahc042_a",
        "[3] AHC051 公式問題: https://atcoder.jp/contests/ahc051/tasks/ahc051_a",
        "[4] AtCoder 提供 ALE-Bench データ（CC-BY-ND-4.0）: https://huggingface.co/datasets/SakanaAI/ALE-Bench",
        "[5] Imajuku et al., ALE-Bench (2025), Appendix A.2.2: https://arxiv.org/html/2506.09050v2",
        "[6] AHC051 公式ケース情報: https://img.atcoder.jp/ahc_standings/ahc051/input.csv\n"
        "     公式各ケース得点: https://img.atcoder.jp/ahc_standings/ahc051/result.csv",
        "[7] 公式結果 JSON: https://atcoder.jp/contests/ahc028/results/json\n"
        "     https://atcoder.jp/contests/ahc042/results/json / https://atcoder.jp/contests/ahc051/results/json",
    ]
    story.extend(p(item, sty["tiny"]) for item in references)
    story.append(p("アダプタの設計には公式問題文・ツールのみを使用。参加者の解法コードは使用していない。"
                   "順位資料はソルバーの調整に使用していない。\nsummary SHA256: " + summary_hash, sty["tiny"]))
    return story


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--summary", type=Path, default=ROOT / "results/random_holdout/summary.json")
    parser.add_argument("--output", type=Path, default=ROOT / "output/pdf/ahc_random_holdout_report.pdf")
    args = parser.parse_args()
    raw = args.summary.read_bytes()  # Required; there is no sample-data fallback.
    summary = json.loads(raw)
    validate(summary)
    digest = hashlib.sha256(raw).hexdigest()
    date = datetime.fromisoformat(summary["created_utc"]).strftime("%Y-%m-%d")
    pdfmetrics.registerFont(UnicodeCIDFont(FONT))

    def page_decor(canvas, doc):
        canvas.saveState()
        canvas.setFillColor(TEAL)
        canvas.rect(MARGIN, PAGE_H - 25, CONTENT, 3, fill=1, stroke=0)
        canvas.setFont("Helvetica", 8)
        canvas.setFillColor(GRAY)
        canvas.drawString(MARGIN, PAGE_H - 38, "AHC-LAB / RANDOM UNUSED-PROBLEM EXPERIMENT")
        canvas.setStrokeColor(RULE)
        canvas.line(MARGIN, 35, PAGE_W - MARGIN, 35)
        canvas.setFont(FONT, 7)
        canvas.drawString(MARGIN, 23, date + "  |  凍結コード・本番入力・独立採点")
        canvas.drawRightString(PAGE_W - MARGIN, 23, f"{doc.page} / 3")
        canvas.restoreState()

    args.output.parent.mkdir(parents=True, exist_ok=True)
    document = SimpleDocTemplate(
        str(args.output), pagesize=A4, leftMargin=MARGIN, rightMargin=MARGIN,
        topMargin=57, bottomMargin=47,
        title="AHC 未実装3問: 固定した汎用探索の検証",
        author="AHC Solver Lab",
        subject="本番入力の順位換算と、AHC051 の部分集合・全件推定を区別した実験記録",
    )
    document.build(pages(summary, digest), onFirstPage=page_decor, onLaterPages=page_decor)
    from pypdf import PdfReader
    reader = PdfReader(str(args.output))
    if len(reader.pages) != 3:
        raise ValueError(f"Expected 3 pages, got {len(reader.pages)}; render and adjust layout")
    text = "\n".join(page.extract_text() or "" for page in reader.pages)
    for required in ("AHC051", "1,188", "2,000", "推定順位", "95%", "20261121"):
        if required not in text:
            raise ValueError("Missing required PDF text: " + required)
    print(json.dumps({"output": str(args.output), "pages": len(reader.pages),
                      "bytes": args.output.stat().st_size,
                      "sha256": hashlib.sha256(args.output.read_bytes()).hexdigest(),
                      "summary_sha256": digest}, ensure_ascii=False))


if __name__ == "__main__":
    main()
