#!/usr/bin/env python3
"""ミューテーションテスト: テンプレートに現実的なバグを 1 つずつ入れ、テストが落ちる (= kill) か確かめる。

    python3 ahc/tests/mutate.py [--list] [-k NAME_SUBSTRING]... [-j N] [--tests PATTERN]...
                                [--keep] [--timeout SEC]

ahc/templates を ahc/tests/build/mutants/<name>/templates にコピーして 1 か所だけ書き換え、
`run_all.py --quick --templates <copy> -k <patterns>` を子プロセスで走らせる。
  killed   テストが落ちた (狙い通り)        SURVIVED  テストが通った (テスト不足か等価変異)
  stale    old の文字列が 1 回ちょうどは見つからない (テンプレートが変わった。old を直すか消す)
  equivalent  観測できる挙動が変わらない変異 (実行しない。ただし old が 1 回ちょうど見つからなければ stale)
  error  テストが 1 本も選ばれなかった、または変異がコンパイルできなかった (expect_compile_error を付けていないもの)
終了コード: 全ての非等価変異が killed なら 0、そうでなければ 1。
`--tests` は選んだ変異の -k パターンを置き換える (別のテストが殺せるかを、ファイルを直さずに調べる用)。

MUTATIONS の各要素: name, file (templates からの相対), old, new, tests (-k パターンのリスト), why、
任意で extra=[(old, new), ...] (同じファイルへの追加の置換)、equivalent=True、
full=True (--quick を付けずに走らせる。sanitize ビルドでだけ見える変異用)、
expect_compile_error=True (コンパイルエラーで落ちるのが狙いの変異。付けていない変異が run_all.py の出力に
ビルド失敗 (CompileError) を出したら、本来の挙動テストが走っていないので error にする)。
old は現在のテキストにちょうど 1 回現れること。
Ctrl-C (SIGINT / SIGTERM / SIGHUP) で、走っている run_all.py をプロセスグループごと殺して「中断」を出し、128+シグナル番号で終わる。
子の run_all.py には環境変数 AHC_UPDATE_GOLDEN を渡さない (golden を変異後の出力で上書きしないため)。
"""
import argparse
import atexit
import concurrent.futures
import os
import re
import shutil
import signal
import subprocess
import sys
import threading
import time
from pathlib import Path

import common
from run_all import NO_TESTS_STATUS  # noqa: E402  (-k が 1 本も選ばなかったときの終了コード)

HERE = Path(__file__).resolve().parent
TEMPLATES = HERE.parent / 'templates'
MUTANTS = HERE / 'build' / 'mutants'

SA = ['test_cpp_units.CppUnits.test_sa']
BEAM = ['test_cpp_units.CppUnits.test_beam']
CHOKUDAI = ['test_cpp_units.CppUnits.test_chokudai']
HELPERS = ['test_cpp_units.CppUnits.test_helpers']
SAMPLES = ['test_samples.SampleTest', 'test_samples.GoldenTest']
PASTE = ['test_paste.']
COMPILE_FAIL = ['test_compile_fail.']


def guard(name, file, macro):
    """インクルードガードを `#pragma once` に替える (貼り付け・結合のテストで落ちるべき)。"""
    return dict(name=name, file=file,
                old=f'#ifndef {macro}\n#define {macro}\n', new='#pragma once\n',
                extra=[(f'#endif // {macro}', '')],
                tests=PASTE, expect_compile_error=True,
                why='ガードを #pragma once にすると、手で貼った main.cpp で警告 (-Werror) になる')


MUTATIONS = [
    # ---- sa.cpp
    dict(name='accept_zero_gain', file='sa.cpp', old='if (gain >= 0) return true;', new='if (gain > 0) return true;',
         tests=SA, why='gain == 0 の手は必ず受理する (平らな地形を歩けなくなる)'),
    dict(name='accept_table_swap', file='sa.cpp', old='if (gain < t * detail::log_table[idx]) return false;',
         new='if (gain < t * detail::log_table[idx + 1]) return false;', tests=SA,
         why='棄却側の表の引き間違い (受理確率が exp(gain/t) からずれる)'),
    dict(name='accept_cutoff', file='sa.cpp', old='gain < -37.0 * t', new='gain < -3.0 * t', tests=SA,
         why='早期棄却の閾値が厳しすぎ、受理確率 5% 以下の悪化が全部棄却される'),
    dict(name='anneal_steps_overrun', file='sa.cpp', old='std::min(poll, cfg.steps - static_cast<unsigned>(done))', new='poll',
         tests=SA, why='steps が poll の倍数でないと、指定した試行回数を超えて step を呼ぶ'),
    dict(name='anneal_progress', file='sa.cpp', old='done * inv_steps', new='(done + 1) * inv_steps', tests=SA,
         why='steps 指定時の progress が 1 つずれる (最初が 0 にならない)'),
    dict(name='anneal_cooling_dir', file='sa.cpp', old='std::log(cfg.cold) - log_hot', new='log_hot - std::log(cfg.cold)',
         tests=SA, why='温度が hot → cold ではなく逆に動く'),
    dict(name='search_best_ge', file='sa.cpp', old='if (state.score > best_score) {', new='if (state.score >= best_score) {',
         tests=SA, why='同点でも最良を更新する (improvements と on_best の回数が変わる)'),
    dict(name='reversible_swap', file='sa.cpp', old='if (keep) state.commit(move); else state.undo(move);',
         new='if (keep) state.undo(move); else state.commit(move);', tests=SA,
         why='search_reversible で commit と undo が逆'),
    dict(name='weighted_le', file='sa.cpp', old='if (draw < weights[i]) return i;', new='if (draw <= weights[i]) return i;',
         tests=SA, why='weighted_index の境界が 1 つずれ、重み 0 の要素が選ばれ得る'),
    dict(name='undolog_order', file='sa.cpp', old='history.emplace_back(&cell, cell);\n        cell = value;',
         new='cell = value;\n        history.emplace_back(&cell, cell);', tests=SA,
         why='UndoLog::set が書き換えた後の値を記録し、undo しても戻らない'),
    dict(name='param_trailing', file='sa.cpp', old=" && *end == '\\0'", new='', tests=SA,
         why='P_X=12abc のような末尾ゴミを数値 12 として受け入れる'),
    dict(name='rng_index', file='sa.cpp', old='* static_cast<std::uint32_t>(n)) >> 32)', new='* static_cast<std::uint32_t>(n)) >> 33)',
         tests=SA, why='Rng::index の範囲が [0, n/2) になる'),
    # ---- beam.cpp
    dict(name='dedup_keep_first', file='beam.cpp',
         old='else { ++result.stats.duplicates; if (better(candidates[i], candidates[picked[slot]])) picked[slot] = static_cast<int>(i); }',
         new='else { ++result.stats.duplicates; }', tests=BEAM,
         why='hash が重複したとき、評価値の高い方ではなく先に出た方を残す'),
    dict(name='best_to_front', file='beam.cpp',
         old='if (picked.size() > 1) std::iter_swap(picked.begin(), std::min_element(picked.begin(), picked.end(), better_idx));',
         new='', tests=BEAM, why='picked の先頭が 1 位でなくなり final_rank / final_trace が 1 位を指さない'),
    dict(name='finish_margin_all', file='beam.cpp', old='if (i > 0 && !candidates.empty()) break;', new='(void)0;',
         tests=BEAM, why='finish_margin に入っても全ての親を展開し続け、幅 1 で終われない'),
    dict(name='try_widths_continue', file='beam.cpp', old='if (r.timed_out) break;', new='if (r.timed_out) continue;',
         tests=BEAM, why='時間切れの後も次の幅を試し、制限時間を超える'),
    dict(name='deadline_nan', file='beam.cpp', old='if (!(ms > 0)) return start;', new='if (ms <= 0) return start;',
         tests=BEAM, why='deadline(NaN) が NaN のまま時刻計算に入る'),
    dict(name='unique_stamp', file='beam.cpp', old='if (++stamp == 0)', new='if (++stamp == 1)', tests=BEAM,
         why='世代スタンプの桁あふれ処理が早すぎ・誤りで、古い slot が生き残る/消える'),
    dict(name='final_trace_back', file='beam.cpp', old='result.final_trace = next.front().trace;',
         new='result.final_trace = next.back().trace;', tests=BEAM, why='final_trace が 1 位ではなく最後の盤面を指す'),
    dict(name='custom_admit_order', file='beam.cpp', old='std::sort(candidates.begin(), middle, better);', new='',
         tests=BEAM, why='自前 admit のとき上位候補の整列を省き、優先順に判定されない'),
    # ---- chokudai.cpp
    dict(name='dominance_flip', file='chokudai.cpp', old='if (old.score >= score) { ++stats.dominated; return; }',
         new='if (old.score <= score) { ++stats.dominated; return; }', tests=CHOKUDAI,
         why='同じ key で点数が高い方を捨てる'),
    dict(name='restore_short', file='chokudai.cpp', old='for (int id = best_parent; id > 0; id = nodes[id].parent)',
         new='for (int id = best_parent; id > 1; id = nodes[id].parent)', tests=CHOKUDAI,
         why='手順の復元が根の 1 つ下で止まり、最初の手が欠ける'),
    dict(name='final_level', file='chokudai.cpp', old='if (d + 1 == opt.depth) {', new='if (d + 2 == opt.depth) {',
         tests=CHOKUDAI, why='最終層の判定が 1 つずれる'),
    dict(name='reuse_early', file='chokudai.cpp',
         old='                    });\n                    if constexpr (std::is_copy_assignable_v<State>) free_states.push_back(sidx);\n',
         new='                    });\n',
         extra=[('++stats.expanded;', '++stats.expanded; if constexpr (std::is_copy_assignable_v<State>) free_states.push_back(sidx);')],
         tests=CHOKUDAI, why='親の State を generate の最中に再利用に回し、読んでいる最中に上書きされる'),
    dict(name='cap_check', file='chokudai.cpp', old='if (stats.stored == opt.node_cap) return;', new='',
         tests=CHOKUDAI, why='node_cap を超えて保存する'),
    # ---- helpers
    dict(name='argmin_tie_last', file='arg_index.hpp', old='better(value, *best_value)', new='!better(*best_value, value)',
         tests=HELPERS, why='同点のとき先の番号ではなく後の番号を選ぶ'),
    dict(name='route_together', file='route_moves.hpp', old='to_pickup + middle + from_delivery - edge;',
         new='to_pickup + middle + from_delivery;', tests=HELPERS, why='同じ隙間に 2 点挿入する費用で元の辺を引き忘れる'),
    dict(name='route_prefix_strict', file='route_moves.hpp', old='if (first < 0 || collect < prefix)',
         new='if (first < 0 || collect > prefix)', tests=HELPERS, why='集荷の最小の増分ではなく最大を覚える'),
    dict(name='insert_order', file='route_moves.hpp',
         old='path.insert(path.begin() + where.delivery_gap + 1, delivery);\n    path.insert(path.begin() + where.pickup_gap + 1, pickup);',
         new='path.insert(path.begin() + where.pickup_gap + 1, pickup);\n    path.insert(path.begin() + where.delivery_gap + 1, delivery);',
         tests=HELPERS, why='集荷を先に挿すと配達の隙間番号がずれる'),
    # ---- samples
    dict(name='grid_fallback', file='samples/beam_grid.cpp', old='if (best.best_rank && *best.best_rank > fallback) {',
         new='(void)fallback;  // 比較だけを消す (未使用警告 -Werror でビルドが落ちないように)\n    if (best.best_rank) {',
         tests=SAMPLES, why='ビームの答えが予備解より悪くても (同点でも) 採用する'),
    dict(name='goal_simulate', file='samples/beam_goal.cpp', old='simulate(path) == static_cast<int>(path.size()) && ',
         new='', tests=SAMPLES, equivalent=True,
         why='等価: 検算が効くのは path.size() < fallback.size() のときだけ。STAY は踏み終えた盤面しか emit せず、'
             '層はちょうど depth (= 予備解の手数) 回回るので、踏み終えていない手順の長さは必ず depth で、長さの条件が先に落とす。'
             '踏み終えた手順は実手だけで構成され simulate(path) == path.size() が常に成り立つ。hash の衝突は dedup にしか影響しない'),
    # ---- 査読で足した変異
    dict(name='cd_est_ignores_state_size', file='chokudai.cpp', old='static_cast<double>(states.count) * sizeof(State)',
         new='static_cast<double>(states.count)', tests=CHOKUDAI,
         why='片付けの時間の見積もりが State の大きさを掛け忘れ、重い盤面で期限を超える'),
    dict(name='cd_width_le', file='chokudai.cpp', old='count < opt.width &&', new='count <= opt.width &&', tests=CHOKUDAI,
         why='1 パス・1 深さあたりの展開数が width + 1 になる'),
    dict(name='bm_timeout_cand_stat', file='beam.cpp',
         old='result.stats.candidates += candidates.size();\n                result.timed_out = true;',
         new='result.timed_out = true;', tests=BEAM, why='親のループの途中で時間切れになると、それまでの候補数が stats に入らない'),
    dict(name='bm_final_expired_chk', file='beam.cpp',
         old='        if (expired()) { result.timed_out = true; return result; }\n        result.final_rank',
         new='        result.final_rank', tests=BEAM, why='最後の apply の途中で期限が来ても、その層を完了として確定する'),
    dict(name='sa_weighted_u32', file='sa.cpp', old='std::uint64_t{0})', new='0u)', tests=SA,
         why='weighted_index の重みの合計が 32 bit で桁あふれし、分布が歪む / 合計が 0 になる'),
    dict(name='sa_anneal_time_in_steps', file='sa.cpp', old='if (now >= cfg.limit_ms || (cfg.steps && done >= cfg.steps)) break;',
         new='if ((cfg.steps && done >= cfg.steps) || (!cfg.steps && now >= cfg.limit_ms)) break;', tests=SA,
         why='steps 指定でも時計の期限は守る、という規則が消える'),
    dict(name='goal_dup', file='samples/goal_problem.hpp', old=' || target_at[cell] >= 0) return false;',
         new=') return false;', tests=SAMPLES, why='目標マスの重複を入力検査が通し、目標が踏み終わらなくなる'),
    dict(name='goal_oob_target', file='samples/goal_problem.hpp', old='tr[i] >= h || tc[i] < 0', new='tr[i] > h || tc[i] < 0',
         tests=['test_samples.SampleTest.test_malformed_inputs'], full=True, why='行番号 H を入力検査が通し、target_at の範囲外に書く'),
    dict(name='grid_depth', file='samples/beam_grid.cpp', old='turn == steps ? 0', new='turn == steps - 1 ? 0', tests=SAMPLES,
         why='最終層でも出口の見積もりを足し、最終層の評価値が真の得点でなくなる'),
    dict(name='cdgrid_fallback', file='samples/chokudai_grid.cpp', old='root.score + (turns ? points[neighbor(0, outward)] : 0)',
         new='root.score', tests=SAMPLES, why='予備解の得点が手順の真の得点より低く登録され、悪い答えに置き換わり得る'),
    # ---- REGRESSIONS: 直したバグを入れ戻す
    dict(name='reg_shortlist_quadratic', file='beam.cpp', old='chunk = std::max({rem * 2, rem + 32, chunk * 2});',
         new='chunk = std::max({rem * 2, rem + 32, std::size_t{0}});', tests=BEAM,
         why='切り出しが倍々にならず、重複だらけの層で nth_element を毎回やり直し 2 乗時間になる (release 限定の速度ガード)'),
    dict(name='reg_scan_rest_at_once', file='beam.cpp', old='if (opt.shortlist > 0) {\n                        chunk = std::max(',
         new='if (opt.shortlist > 0 && pos == 0) {\n                        chunk = std::max(', tests=BEAM,
         why='切り出しが最初の 1 回だけになり、幅に満たないと残り全部を 1 回で走査する (重複が中程度の層で stats.duplicates が桁違いに増える)'),
    dict(name='reg_finish_margin_empty', file='beam.cpp', old='if (i > 0 && !candidates.empty()) break;',
         new='if (i > 0) break;', tests=BEAM, why='最初の親が候補を出さないのに幅 1 の打ち切りで層が空になる'),
    dict(name='reg_try_widths_deduction', file='beam.cpp', old='WidthResults<RunAction, RunRank> best;',
         new='WidthResults<RunAction, std::conditional_t<std::is_void_v<Rank>, int, Rank>> best;', tests=BEAM,
         expect_compile_error=True,
         why='型引数を省略した try_widths で Rank が void/int になる'),
    dict(name='reg_search_rank_default', file='beam.cpp', old='template<class Move, class Rank, class State',
         new='template<class Move, class Rank = int, class State', tests=COMPILE_FAIL,
         why='search の Rank が黙って int になり、評価値が丸められる'),
    dict(name='reg_admission_temporary', file='beam.cpp', old='auto admission(auto endpoint) & {',
         new='auto admission(auto endpoint) {', tests=COMPILE_FAIL,
         why='一時オブジェクトから admission を呼べてしまい this がぶら下がる'),
    dict(name='reg_chokudai_free_on_return', file='chokudai.cpp', old='    levels.resize(1);\n',
         new='    levels.resize(1);\n    std::unique_ptr<Storage> release_at_return(std::exchange(previous, nullptr));\n',
         extra=[('#include <limits>\n', '#include <limits>\n#include <memory>\n')],
         tests=CHOKUDAI, why='search から戻るときに盤面の領域を解放し、期限を越える (生存数のテスト)'),
    dict(name='reg_release_noop', file='chokudai.cpp', old='[] { delete std::exchange(previous, nullptr); }',
         new='[] {}', tests=CHOKUDAI, why='release_memory() が保存した盤面を解放しない (生存数のテスト)'),
    guard('reg_guard_arg_index', 'arg_index.hpp', 'AHC_ARG_INDEX_HPP'),
    guard('reg_guard_route_moves', 'route_moves.hpp', 'AHC_ROUTE_MOVES_HPP'),
    guard('reg_guard_contest_start', 'contest_start.hpp', 'AHC_CONTEST_START_HPP'),
    guard('reg_guard_sa', 'sa.cpp', 'AHC_SA_TEMPLATE_CPP'),
    guard('reg_guard_beam', 'beam.cpp', 'AHC_BEAM_TEMPLATE_CPP'),
    guard('reg_guard_chokudai', 'chokudai.cpp', 'AHC_CHOKUDAI_TEMPLATE_CPP'),
]

print_lock = threading.Lock()


def say(line):
    with print_lock:
        print(line, flush=True)


def mutate_text(m, text):
    """text に変異を当てる。(新しい text, None)、old が 1 回ちょうどでなければ (None, 理由)。"""
    for old, new in [(m['old'], m['new'])] + list(m.get('extra', [])):
        n = text.count(old)
        if n != 1:
            return None, f'old text found {n} times in {m["file"]}: {old[:70]!r}'
        text = text.replace(old, new)
    return text, None


def apply_mutation(m, root):
    """root/<file> を書き換える。old が 1 回ちょうどでなければ理由の文字列を返す (成功なら None)。"""
    path = root / m['file']
    if not path.is_file():
        return f'file not found: {m["file"]}'
    text, problem = mutate_text(m, path.read_text(encoding='utf-8'))
    if problem:
        return problem
    path.write_text(text, encoding='utf-8')
    return None


# 変異のコンパイル失敗: common.compile_cpp は "compile failed: <コンパイラ> ..." の CompileError を投げる。
# unittest の出力では traceback の最後の行 (`common.CompileError: compile failed: ...`) や、テストが
# self.fail(str(err)) した行 (`AssertionError: compile failed: ...`) として行頭に出る。
# test_compile_fail.py の正常系は assertRaises で受け、診断の本文しか比べないので出力に出ない。
BUILD_FAILURE_RE = re.compile(r'^(?:[\w.]+: )?' + re.escape(common.COMPILE_FAILED) + r'\S+ ', re.M)


def has_build_failure(output):
    return bool(BUILD_FAILURE_RE.search(output or ''))


def child_env():
    """子の run_all.py に渡す環境。AHC_UPDATE_GOLDEN があると GoldenTest が本物の golden を変異後の出力で上書きして通ってしまう。"""
    return {k: v for k, v in os.environ.items() if k != 'AHC_UPDATE_GOLDEN'}


# 実行中の子 (run_all.py)。Ctrl-C / SIGTERM / SIGHUP で全部殺すために持つ (ahc/run.py と同じ方式)
_lock = threading.Lock()
_children = set()
_stopping = False
_last_signal = None


def kill_group(p):
    try:
        os.killpg(p.pid, signal.SIGKILL)
    except OSError:
        try:
            p.kill()
        except OSError:
            pass


def kill_all_children():
    """実行中の子をプロセスグループごと殺し、以降に始まるものもすぐ殺させる"""
    global _stopping
    with _lock:
        _stopping = True
        for p in list(_children):
            kill_group(p)


def install_signal_handlers():
    """SIGINT / SIGTERM / SIGHUP を KeyboardInterrupt にする。最初の 1 回のあとは何もしないハンドラにして、
    後始末の最中に 2 発目が来ても中断されない (SIG_IGN にしないのは受信済みの 2 発目が OSError になるため)。
    SIGINT が無視で継承されていても (バックグラウンド起動など) 上書きして拾う。"""
    sigs = [getattr(signal, n) for n in ('SIGINT', 'SIGTERM', 'SIGHUP') if hasattr(signal, n)]

    def ignore(signum, frame):
        pass

    def handler(signum, frame):
        global _last_signal
        for sig in sigs:
            signal.signal(sig, ignore)
        if _last_signal is None:
            _last_signal = signum
            atexit.register(lambda: [signal.signal(x, signal.SIG_IGN) for x in sigs])
        raise KeyboardInterrupt
    for sig in sigs:
        signal.signal(sig, handler)


def failing_ids(output):
    ids = []
    for line in output.splitlines():
        mt = re.match(r'(?:FAIL|ERROR): (\S+) \((\S+)\)(?: (.*))?', line)
        if mt:
            tid = mt.group(2)
            ids.append(tid[:-len(mt.group(1)) - 1] if tid.endswith('.' + mt.group(1)) else tid)
    return ids


def run_one(m, patterns, timeout, keep):
    name = m['name']
    if m.get('equivalent'):
        # 実行はしないが、old が消えていたら (テンプレートが変わっていたら) stale と報告する
        path = TEMPLATES / m['file']
        problem = (mutate_text(m, path.read_text(encoding='utf-8'))[1] if path.is_file()
                   else f'file not found: {m["file"]}')
        if problem:
            return dict(name=name, status='stale', secs=0, detail=problem)
        return dict(name=name, status='equivalent', secs=0, detail=m['why'])
    root = MUTANTS / name / 'templates'
    shutil.rmtree(MUTANTS / name, ignore_errors=True)
    shutil.copytree(TEMPLATES, root, ignore=shutil.ignore_patterns('__pycache__'))
    problem = apply_mutation(m, root)
    if problem:
        shutil.rmtree(MUTANTS / name, ignore_errors=True)
        return dict(name=name, status='stale', secs=0, detail=problem)
    cmd = [sys.executable, str(HERE / 'run_all.py')] + ([] if m.get('full') else ['--quick']) + ['--templates', str(root)]
    for p in patterns:
        cmd += ['-k', p]
    t0 = time.time()
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                            start_new_session=True, env=child_env())
    with _lock:
        _children.add(proc)
        if _stopping:
            kill_group(proc)
    timed_out = False
    try:
        out, _ = proc.communicate(timeout=timeout)
    except subprocess.TimeoutExpired:
        timed_out = True
        kill_group(proc)
        out, _ = proc.communicate()
    finally:
        with _lock:
            _children.discard(proc)
    secs = time.time() - t0
    (MUTANTS / name).mkdir(parents=True, exist_ok=True)
    if keep:
        (MUTANTS / name / 'log.txt').write_text(' '.join(cmd) + '\n' + (out or ''), encoding='utf-8')
    ran = re.search(r'^Ran (\d+) tests?', out or '', re.M)
    if timed_out:
        status, detail = 'killed (timeout)', f'no result within {timeout} s'
    elif proc.returncode == NO_TESTS_STATUS or 'に一致するテストがない' in (out or ''):
        # run_all.py が「-k に一致するテストがない」で終わった。落ちたのではなく選択ゼロ
        status, detail = 'error', 'no test was selected by ' + ' '.join(patterns)
    elif proc.returncode == 0:
        if not ran or int(ran.group(1)) == 0:
            status, detail = 'error', 'no test was selected by ' + ' '.join(patterns)
        else:
            status, detail = 'SURVIVED', f'{ran.group(1)} tests passed'
    elif has_build_failure(out) and not m.get('expect_compile_error'):
        # ビルドが失敗しただけで、狙った挙動のテストは走っていない。killed と数えない
        status, detail = 'error', 'the mutant does not compile (add expect_compile_error=True if that is the intent)'
    else:
        ids = failing_ids(out or '')
        status, detail = 'killed', '; '.join(dict.fromkeys(ids))[:300] or 'tests failed (exit %d)' % proc.returncode
    if not keep:
        shutil.rmtree(MUTANTS / name, ignore_errors=True)
    return dict(name=name, status=status, secs=secs, detail=detail,
                compile_error=status.startswith('killed') and has_build_failure(out))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--list', action='store_true', help='変異を列挙して終わる')
    ap.add_argument('-k', action='append', default=[], metavar='NAME', help='名前に含まれる文字列 (複数で OR)')
    ap.add_argument('-j', type=int, default=max(1, (os.cpu_count() or 2) // 2), help='並列数')
    ap.add_argument('--tests', action='append', default=[], metavar='PATTERN',
                    help='選んだ変異の -k パターンを置き換える (複数で OR)')
    ap.add_argument('--keep', action='store_true', help='変異のコピーとログを消さない')
    ap.add_argument('--timeout', type=float, default=600, help='1 変異あたりの秒数 (超えたら killed (timeout))')
    a = ap.parse_args()

    names = [m['name'] for m in MUTATIONS]
    assert len(names) == len(set(names)), 'duplicate mutation names'
    chosen = [m for m in MUTATIONS if not a.k or any(k in m['name'] for k in a.k)]
    if a.list:
        for m in chosen:
            flag = ' [equivalent]' if m.get('equivalent') else ''
            print(f'{m["name"]:28} {m["file"]:26} -k {" -k ".join(a.tests or m["tests"])}{flag}\n    {m["why"]}')
        return 0
    if not chosen:
        print('no mutation matches', a.k)
        return 1

    t0 = time.time()

    def job(m):
        r = run_one(m, a.tests or m['tests'], a.timeout, a.keep)
        label = {'killed': 'killed   ', 'killed (timeout)': 'killed (timeout) ', 'SURVIVED': 'SURVIVED ',
                 'stale': 'stale    ', 'equivalent': 'equivalent ', 'error': 'error    '}[r['status']]
        if not _stopping:  # 中断で殺された変異は表示しない
            detail = 'by ' + r['detail'] if r['status'] == 'killed' else r['detail']
            via = '  [compile error]' if r.get('compile_error') else ''
            say(f'{label}{r["name"]}  ({r["secs"]:.1f} s)  {detail}{via}')
        return r

    install_signal_handlers()
    ex = concurrent.futures.ThreadPoolExecutor(max_workers=max(1, a.j))
    try:
        futures = [ex.submit(job, m) for m in chosen]
        # 無期限に待つとシグナルがワーカースレッド宛のとき起きない。短いタイムアウトで待ち直して必ず拾う
        pending = set(futures)
        while pending:
            _, pending = concurrent.futures.wait(pending, timeout=0.1)
        results = [f.result() for f in futures]
    except BaseException:
        # Ctrl-C / SIGTERM など: 未着手を取り消し、走っている子 (とその子孫) を殺してから再送出
        ex.shutdown(wait=False, cancel_futures=True)
        kill_all_children()
        raise
    ex.shutdown()
    if not a.keep:
        try:
            (MUTANTS).rmdir()
        except OSError:
            pass

    count = {}
    for r in results:
        count[r['status']] = count.get(r['status'], 0) + 1
    print(f'\n{len(results)} mutants: ' + ', '.join(f'{v} {k}' for k, v in sorted(count.items())) +
          f'; wall time {time.time() - t0:.1f} s')
    bad = [r['name'] for r in results if r['status'] in ('SURVIVED', 'stale', 'error')]
    if bad:
        print('not killed: ' + ', '.join(bad))
    via_compile = [r['name'] for r in results if r.get('compile_error')]
    if via_compile:
        print('killed through a compile error (expect_compile_error): ' + ', '.join(via_compile))
    return 1 if bad else 0


def cli():
    """main() を実行する。中断されたらトレースバックなしで「中断」を出し、128+シグナル番号を返す。"""
    try:
        return main()
    except KeyboardInterrupt:
        print('中断', file=sys.stderr)
        return 128 + (_last_signal if _last_signal is not None else int(signal.SIGINT))


if __name__ == '__main__':
    sys.exit(cli())
