#!/usr/bin/env python3
"""AHC の全 seed 並列実行。コンテストのディレクトリ (tools/ がある所) で動かす。
出典: https://github.com/Misodango/kyopro/blob/main/ahc/run.py

    python3 ~/kyopro/ahc/run.py                      # seed 0-99 を ./a.out で
    python3 ~/kyopro/ahc/run.py -s 0-29 -j 6 T0=50   # K=V は環境変数 P_K として渡す
    python3 ~/kyopro/ahc/run.py --save base          # 結果を runs/base.json に保存
    python3 ~/kyopro/ahc/run.py --base base          # runs/base.json と seed ごとに比べる

tools/target/release/tester があれば `tester ./a.out < in > out` (インタラクティブ)、
なければ `./a.out < in > out` のあと `vis in out` で採点する。
出力の最後の `Score = X` を拾う。out/XXXX.txt と out/XXXX.err に出力と stderr を残す。
"""
import argparse
import atexit
import concurrent.futures
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import threading
import time

SCORE_RE = re.compile(r"Score\s*=\s*([-+]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][-+]?\d+)?)")
TOOLS = os.path.join("tools", "target", "release")

# 実行中の子プロセス。Ctrl-C / SIGTERM / SIGHUP で全部殺すために持つ
_POSIX = os.name == "posix"
_lock = threading.Lock()
_children = set()
_stopping = False
_last_signal = None  # 最初に受けたシグナルの番号 (なければ None = SIGINT 扱い)


def _kill_group(p):
    """p をプロセスグループごと殺す (POSIX 以外は p だけ)"""
    try:
        if hasattr(os, "killpg") and hasattr(signal, "SIGKILL"):
            os.killpg(p.pid, signal.SIGKILL)
        else:
            p.kill()
    except OSError:
        try:
            p.kill()
        except OSError:
            pass


def kill_all_children():
    """実行中の子を全部殺し、以降に始まるケースもすぐ殺させる"""
    global _stopping
    with _lock:
        _stopping = True
        for p in list(_children):
            _kill_group(p)


def install_signal_handlers():
    """SIGINT / SIGTERM / SIGHUP を KeyboardInterrupt にして同じ後始末に流す。
    最初の 1 回で 3 つとも何もしないハンドラにする: 後始末 (子を殺して終了) の最中に 2 発目が来て
    中断されたり、終了コードが変わったりするのを防ぐ。後始末は速いので無視してよい。
    SIG_IGN にしないのは、すでに受信済みの 2 発目が「Signal ignored due to race condition」の
    OSError (threading.py 内で traceback になる) を起こすため"""
    sigs = [getattr(signal, n) for n in ("SIGINT", "SIGTERM", "SIGHUP") if hasattr(signal, n)]

    def ignore(signum, frame):
        pass

    def handler(signum, frame):
        global _last_signal
        for sig in sigs:  # 先に無視へ切り替える (以降のシグナルで後始末が中断されない)
            signal.signal(sig, ignore)
        if _last_signal is None:
            _last_signal = signum
            # 終了処理 (インタプリタの片付け) の中でハンドラが既定に戻される隙間にも
            # 遅れて来たシグナルで死なないよう、atexit で SIG_IGN にする
            atexit.register(lambda: [signal.signal(x, signal.SIG_IGN) for x in sigs])
        raise KeyboardInterrupt
    for sig in sigs:
        signal.signal(sig, handler)


def interrupted_status():
    """中断したときの終了コード 128 + シグナル番号 (記録がなければ SIGINT = 130)"""
    return 128 + (_last_signal if _last_signal is not None else int(signal.SIGINT))


def run_cli(main):
    """main() を実行し、中断されたらトレースバックなしで「中断」を出して 128+シグナル で終わる"""
    try:
        main()
    except KeyboardInterrupt:
        print("中断", file=sys.stderr)
        sys.exit(interrupted_status())


def parse_seeds(spec):
    """'0-3,7' -> [0, 1, 2, 3, 7]。不正な指定は ValueError。重複は最初のものだけ残す"""
    seeds = []
    for part in spec.split(","):
        part = part.strip()
        if not part:
            continue
        try:
            if "-" in part:
                a, b = part.split("-")
                lo, hi = int(a), int(b)
                if lo > hi:
                    raise ValueError("empty range")
                seeds += range(lo, hi + 1)
            else:
                seeds.append(int(part))
        except ValueError:
            raise ValueError("bad seed spec %r (例: 0-99 や 1,3,5-7)" % part) from None
    return list(dict.fromkeys(seeds))


def parse_params(kvs):
    d = {}
    for kv in kvs:
        k, sep, v = kv.partition("=")
        if not sep or not k:
            raise ValueError("param must be K=V: %r" % kv)
        d[k] = v
    return d


def check_run_args(ap, a):
    """seed / -j / --timeout / コマンド / vis を実行前に検査して (seeds, cmd) を返す。だめなら ap.error"""
    try:
        seeds = parse_seeds(a.seeds)
    except ValueError as e:
        ap.error(str(e))
    if not seeds:
        ap.error("no seeds in %r" % a.seeds)
    if a.jobs < 1:
        ap.error("-j must be >= 1")
    if not a.timeout > 0:
        ap.error("--timeout must be > 0")
    if a.timeout > 86400:  # inf や巨大値は実行中に OverflowError になる
        ap.error("--timeout must be <= 86400 (inf や巨大な値は指定できない)")
    cmd = a.cmd.split()
    if not cmd:
        ap.error("empty command (-c)")
    prog = cmd[0]
    if "/" in prog:
        ok = os.path.isfile(prog) and os.access(prog, os.X_OK)
    else:
        ok = shutil.which(prog) is not None
    if not ok:
        ap.error("command not found or not executable: %s" % prog)
    if not os.path.exists(os.path.join(TOOLS, "tester")):
        vis = os.path.join(TOOLS, "vis")
        if not os.path.exists(vis):
            ap.error("%s がない (tools で cargo build -r を実行する)" % vis)
    return seeds, cmd


def run_one(seed, params, cmd, timeout):
    """1 ケース実行して (score, 秒) を返す。失敗したら score = None"""
    inp = os.path.join("tools", "in", "%04d.txt" % seed)
    outp = os.path.join("out", "%04d.txt" % seed)
    errp = os.path.join("out", "%04d.err" % seed)
    env = dict(os.environ)
    for k, v in params.items():
        env["P_" + k] = str(v)
    tester = os.path.join(TOOLS, "tester")
    interactive = os.path.exists(tester)
    st = time.time()
    with open(inp) as fin, open(outp, "w") as fout:
        p = subprocess.Popen(([tester] if interactive else []) + cmd,
                             stdin=fin, stdout=fout, stderr=subprocess.PIPE,
                             env=env, text=True, errors="replace",
                             start_new_session=_POSIX)
        with _lock:
            _children.add(p)
            if _stopping:
                _kill_group(p)
        try:
            _, log = p.communicate(timeout=timeout)
        except subprocess.TimeoutExpired:
            # tester の子 (a.out) まで含めてプロセスグループごと殺す
            _kill_group(p)
            _, partial = p.communicate()
            # 殺すまでに出た stderr は .err に残す (TLE の seed のデバッグ出力)
            with open(errp, "w") as f:  # 前回の古い .err を残さない
                f.write("TIMEOUT after %g s\n" % timeout)
                f.write(partial or "")
            return None, timeout
        finally:
            with _lock:
                _children.discard(p)
    sec = time.time() - st
    if _stopping:  # 中断で殺した子: 途中までの出力に vis を回さず、.err も上書きしない
        return None, sec
    if not interactive:
        v = subprocess.run([os.path.join(TOOLS, "vis"), inp, outp],
                           capture_output=True, text=True, errors="replace")
        log += v.stdout + v.stderr
    with open(errp, "w") as f:
        f.write(log)
    m = SCORE_RE.findall(log)
    if p.returncode != 0 or not m:
        return None, sec
    return float(m[-1]), sec


def evaluate(params, seeds, cmd, jobs, timeout=10):
    """全 seed を並列に回して {seed: (score, 秒)} を返す"""
    for s in seeds:
        if not os.path.exists(os.path.join("tools", "in", "%04d.txt" % s)):
            sys.exit("tools/in/%04d.txt がない。tools で seq 0 199 > seeds.txt && cargo run -r --bin gen seeds.txt (100-199 だけ書くと 0000 から上書きされる)" % s)
    os.makedirs("out", exist_ok=True)
    global _stopping
    with _lock:
        _stopping = False
    ex = concurrent.futures.ThreadPoolExecutor(jobs)
    try:
        fs = {s: ex.submit(run_one, s, params, cmd, timeout) for s in seeds}
        # 無期限の f.result() で待つと、シグナルが子スレッド宛に届いたときメインスレッドが
        # 起きず固まる (2 発目が別スレッドに配送される)。短いタイムアウトで待ち直して必ず拾う
        pending = set(fs.values())
        while pending:
            _, pending = concurrent.futures.wait(pending, timeout=0.1)
        res = {s: f.result() for s, f in fs.items()}
    except BaseException:
        # Ctrl-C / SIGTERM など: 未着手を取り消し、走っている子を殺してから再送出
        ex.shutdown(wait=False, cancel_futures=True)
        kill_all_children()
        raise
    ex.shutdown()
    return res


def relative(scores, base, minimize):
    """seed ごとの base 比 (大きいほど良い) の平均。AHC の相対評価に近い"""
    rs = []
    for s, x in scores.items():
        b = base.get(s)
        if x is None:
            rs.append(0.0)
        elif not b:
            continue
        elif minimize:
            rs.append(b / x if x else 1.0)
        else:
            rs.append(x / b)
    return sum(rs) / len(rs) if rs else 0.0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params", nargs="*", help="K=V (環境変数 P_K になる)")
    ap.add_argument("-s", "--seeds", default="0-99")
    ap.add_argument("-j", "--jobs", type=int, default=6)
    ap.add_argument("-c", "--cmd", default="./a.out")
    ap.add_argument("--timeout", type=float, default=10, metavar="SEC",
                    help="1 ケースの制限時間 (秒、既定 10)")
    ap.add_argument("--save", help="runs/NAME.json に保存")
    ap.add_argument("--base", help="runs/NAME.json と比べる")
    ap.add_argument("--min", action="store_true", help="スコアが小さいほど良い問題")
    ap.add_argument("-v", action="store_true", help="seed ごとに表示")
    a = ap.parse_intermixed_args()  # オプションの後ろの K=V も受ける
    install_signal_handlers()

    try:
        params = parse_params(a.params)
    except ValueError as e:
        ap.error(str(e))
    seeds, cmd = check_run_args(ap, a)
    # 実行後に保存で失敗しないよう、名前は実行前に検査する
    for opt, name in (("--save", a.save), ("--base", a.base)):
        if name is not None and (not name or any(c and c in name for c in ("/", os.sep, os.altsep))):
            ap.error("%s の名前が不正: %r (空や '/' を含む名前は使えない)" % (opt, name))
    if a.save is not None:
        try:
            os.makedirs("runs", exist_ok=True)
        except OSError as e:
            ap.error("runs/ を作れない: %s" % e)
    base = None
    if a.base is not None:
        bp = os.path.join("runs", a.base + ".json")
        if not os.path.exists(bp):
            ap.error("%s がない (先に --save %s で保存する)" % (bp, a.base))
        with open(bp) as f:
            base = {int(k): v for k, v in json.load(f).items()}
    res = evaluate(params, seeds, cmd, a.jobs, a.timeout)
    scores = {s: r[0] for s, r in res.items()}

    for s in seeds:
        sc, sec = res[s]
        bad = sc is None
        if a.v or bad:
            line = "%04d %12s %6.2fs" % (s, "FAIL" if bad else "%.0f" % sc, sec)
            if base and base.get(s) and not bad:
                line += "  base %12.0f  %+.3f" % (base[s], sc / base[s] - 1)
            print(line)

    ok = [x for x in scores.values() if x is not None]
    print("cases %d  fail %d  mean %.1f  sum %.0f  max time %.2fs" % (
        len(seeds), len(seeds) - len(ok), sum(ok) / max(1, len(ok)), sum(ok),
        max(r[1] for r in res.values())))
    if not ok:
        print("全 %d ケースが失敗した (コマンドと tools を確認する)。%s" % (
            len(seeds), "保存しない。" if a.save is not None else ""), file=sys.stderr)
        sys.exit(1)
    if base:
        win = lose = 0
        for s, x in scores.items():
            b = base.get(s)
            if x is None or b is None or x == b:
                continue
            if (x > b) != a.min:
                win += 1
            else:
                lose += 1
        print("vs %s: relative %.4f  win %d  lose %d" % (
            a.base, relative(scores, base, a.min), win, lose))
    if a.save is not None:
        os.makedirs("runs", exist_ok=True)
        with open(os.path.join("runs", a.save + ".json"), "w") as f:
            json.dump(scores, f)
        print("saved runs/%s.json" % a.save)


if __name__ == "__main__":
    run_cli(main)
