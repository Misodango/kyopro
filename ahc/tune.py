#!/usr/bin/env python3
"""パラメータの自動調整。コンテストのディレクトリで動かす (run.py と同じ前提)。
出典: https://github.com/Misodango/kyopro/blob/main/ahc/tune.py

    python3 ~/kyopro/ahc/tune.py T0=1:1000:log T1=0.01:10:log -s 0-29 -n 60
    python3 ~/kyopro/ahc/tune.py W1=-2:2 WIDTH=100:2000:int TL=500 -n 40

K=lo:hi      一様に探す           K=lo:hi:log  対数で探す (温度など正の値)
K=lo:hi:int  整数                 K=V          固定 (TL=500 で 1 ケースを短くできる)

最初にコードの既定値 (固定以外は P_ を渡さない) で回して基準にし、
seed ごとの基準比の平均 (relative) が一番高いものを探す。
試行は「ランダムに 1 点」か「今の最良を少しずらす」のどちらか。seed の組は全試行で同じ。
Ctrl-C で止めても、それまでの最良を表示する。全試行は runs/tune.tsv に追記する。
"""
import argparse
import math
import os
import random
import shlex
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from run import (check_run_args, evaluate, install_signal_handlers, interrupted_status,  # noqa: E402
                 relative, run_cli)  # noqa: E402


def parse_space(specs):
    """K=lo:hi[:kind] / K=V を (space, fixed) にする。不正な指定は ValueError"""
    space, fixed = {}, {}
    for kv in specs:
        k, sep, v = kv.partition("=")
        if not sep or not k:
            raise ValueError("spec must be K=lo:hi[:lin|log|int] or K=V: %r" % kv)
        if ":" not in v:
            fixed[k] = v
            continue
        p = v.split(":")
        if len(p) > 3:
            raise ValueError("too many ':' in %r" % kv)
        try:
            lo, hi = float(p[0]), float(p[1])
        except ValueError:
            raise ValueError("lo/hi must be numbers: %r" % kv) from None
        if not (math.isfinite(lo) and math.isfinite(hi)):
            raise ValueError("lo/hi must be finite: %r" % kv)
        kind = p[2] if len(p) > 2 else "lin"
        if kind not in ("lin", "log", "int"):
            raise ValueError("unknown kind %r in %r (lin/log/int)" % (kind, kv))
        if kind == "log" and not (lo > 0 and hi > 0):
            raise ValueError("log needs lo, hi > 0: %r" % kv)
        space[k] = (lo, hi, kind)
    if not space:
        raise ValueError("探索する変数がない (K=lo:hi の形で 1 つは指定する)")
    return space, fixed


# 範囲を [0, 1] に正規化してから動かす
def to_unit(x, lo, hi, kind):
    if kind == "log":
        return (math.log(x) - math.log(lo)) / (math.log(hi) - math.log(lo))
    return (x - lo) / (hi - lo)


def from_unit(u, lo, hi, kind):
    u = min(1.0, max(0.0, u))
    if kind == "log":
        return math.exp(math.log(lo) + u * (math.log(hi) - math.log(lo)))
    x = lo + u * (hi - lo)
    return int(round(x)) if kind == "int" else x


def _item(k, v):
    return "%s=%.6g" % (k, v) if isinstance(v, float) else "%s=%s" % (k, v)


def fmt(params):
    return " ".join(_item(k, v) for k, v in params.items())


def fmt_args(params):
    """shell にそのまま貼れる K=V (各要素を quote する)"""
    return " ".join(shlex.quote(_item(k, v)) for k, v in params.items())


def run_py_command():
    """案内する run.py の起動形。~/kyopro/ahc/run.py が実体ならその表記、違えば絶対パス"""
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "run.py")
    home = os.path.expanduser("~/kyopro/ahc/run.py")
    try:
        same = os.path.samefile(path, home)
    except OSError:
        same = False
    return "python3 " + ("~/kyopro/ahc/run.py" if same else shlex.quote(path))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("specs", nargs="+")
    ap.add_argument("-s", "--seeds", default="0-29")
    ap.add_argument("-j", "--jobs", type=int, default=6)
    ap.add_argument("-c", "--cmd", default="./a.out")
    ap.add_argument("--timeout", type=float, default=10, metavar="SEC",
                    help="1 ケースの制限時間 (秒、既定 10)")
    ap.add_argument("-n", "--trials", type=int, default=50)
    ap.add_argument("--min", action="store_true", help="スコアが小さいほど良い問題")
    a = ap.parse_intermixed_args()  # オプションの後ろの K=V も受ける
    install_signal_handlers()

    try:
        space, fixed = parse_space(a.specs)
    except ValueError as e:
        ap.error(str(e))
    seeds, cmd = check_run_args(ap, a)
    os.makedirs("runs", exist_ok=True)
    log = open(os.path.join("runs", "tune.tsv"), "a")

    def score_of(res):
        return {s: r[0] for s, r in res.items()}

    print("base (code defaults) %s" % fmt(fixed))
    base = score_of(evaluate(fixed, seeds, cmd, a.jobs, a.timeout))
    failed = [s for s in seeds if base[s] is None]
    if failed:
        print("warn: base で失敗した seed があります: %s" % " ".join(map(str, failed)),
              file=sys.stderr)
    if len(failed) == len(seeds):
        sys.exit("base が全 seed で失敗したので基準にできない (コマンドと tools を確認する)")
    if not any(base.values()):
        sys.exit("基準 (base) のスコアが全 seed で 0 なので相対評価ができない")

    best, best_rel = None, 1.0  # None = コードの既定値
    best_u = {k: random.random() for k in space}
    interrupted = False
    try:
        for t in range(a.trials):
            # 序盤は広く、終盤は最良の近くを細かく
            sigma = 0.3 * (1 - t / a.trials) + 0.05
            if best is None or random.random() < 0.25:
                u = {k: random.random() for k in space}
            else:
                u = dict(best_u)
                keys = [k for k in space if random.random() < 0.5] or [random.choice(list(space))]
                for k in keys:
                    u[k] = min(1.0, max(0.0, u[k] + random.gauss(0, sigma)))
            params = {k: from_unit(u[k], *space[k]) for k in space}
            sc = score_of(evaluate({**fixed, **params}, seeds, cmd, a.jobs, a.timeout))
            rel = relative(sc, base, a.min)
            fail = sum(v is None for v in sc.values())
            mark = ""
            if rel > best_rel:
                best, best_rel, best_u, mark = params, rel, u, "  *best*"
            print("[%3d/%d] rel %.4f fail %d  %s%s" % (t + 1, a.trials, rel, fail, fmt(params), mark))
            log.write("%.5f\t%d\t%s\n" % (rel, fail, fmt({**fixed, **params})))
            log.flush()
    except KeyboardInterrupt:
        print("\n中断")
        interrupted = True

    try:
        report(a, fixed, best, best_rel)
    finally:
        if interrupted:  # 最良は表示したうえで、中断したことを終了コードで伝える
            sys.exit(interrupted_status())


def report(a, fixed, best, best_rel):
    print("=" * 60)
    if best is None:
        print("既定値より良いものは見つからなかった")
        return
    print("best rel %.4f (base 比)" % best_rel)
    print("別の seed でも確認する (seed 100-199 の基準は 1 回だけ保存すればよい):")
    run = run_py_command() + " -s 100-199"
    if a.jobs != 6:
        run += " -j %d" % a.jobs
    if a.min:
        run += " --min"
    if a.cmd != "./a.out":
        run += " -c " + shlex.quote(a.cmd)
    if a.timeout != 10:
        run += " --timeout %g" % a.timeout
    print(("  %s --save def %s" % (run, fmt_args(fixed))).rstrip())
    print("  %s --base def %s" % (run, fmt_args({**fixed, **best})))
    print("コードの既定値に書き戻す:")
    for k, v in best.items():
        print('  param("%s", %.6g)' % (k, v))


if __name__ == "__main__":
    run_cli(main)
