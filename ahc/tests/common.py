"""AHC テンプレートのテスト用共通部品 (標準ライブラリのみ)。
出典: https://github.com/Misodango/kyopro/blob/main/ahc/tests/common.py

コンパイル (内容ハッシュでキャッシュ)、並列コンパイル、環境変数をそろえた実行、
acc テンプレートとの結合 (bundle.py) をまとめる。テストは `import common` で使う。

環境変数: AHC_TEMPLATES_DIR (テンプレの場所を差し替える), AHC_TEST_QUICK=1, AHC_TEST_TIMING=1,
AHC_TEST_CXX (カンマ区切りのコンパイラ), AC_LIBRARY (AtCoder Library の場所),
AHC_TEST_MEM_LIMIT_MB (テスト用バイナリのメモリ上限 MB。既定 4096、0 で無効)。
"""
from __future__ import annotations

import concurrent.futures
import functools
import hashlib
import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
AHC = REPO / 'ahc'
TESTS = AHC / 'tests'
BUILD = TESTS / 'build'
INCLUDE_DIR = REPO / 'include'  # acc/cpp/main.cpp が LOCAL のとき読む include/debug_print.hpp などの場所

MODES = {
    'release': ['-std=c++20', '-O2'],
    'sanitize': ['-std=c++20', '-O1', '-g', '-fno-omit-frame-pointer',
                 '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                 '-D_GLIBCXX_DEBUG', '-D_GLIBCXX_DEBUG_PEDANTIC'],
}


def templates_dir() -> Path:
    """テンプレートのあるディレクトリ。環境変数 AHC_TEMPLATES_DIR があればそれ。"""
    v = os.environ.get('AHC_TEMPLATES_DIR')
    return Path(v).resolve() if v else AHC / 'templates'


def quick() -> bool:
    return os.environ.get('AHC_TEST_QUICK') == '1'


def timing() -> bool:
    return os.environ.get('AHC_TEST_TIMING') == '1'


@functools.lru_cache(maxsize=None)
def _compilers(env, q, has_clang) -> tuple:
    if env:
        return tuple(c.strip() for c in env.split(',') if c.strip())
    return ('g++', 'clang++') if has_clang and not q else ('g++',)


def compilers() -> list[str]:
    """テストに使うコンパイラ。AHC_TEST_CXX、なければ g++ と (あれば、quick でなければ) clang++。"""
    return list(_compilers(os.environ.get('AHC_TEST_CXX'), quick(),
                           shutil.which('clang++') is not None))


@functools.lru_cache(maxsize=None)
def _ac_library():
    cands = []
    if os.environ.get('AC_LIBRARY'):
        cands.append(Path(os.environ['AC_LIBRARY']))
    home = Path.home()
    cands += [REPO / 'ac-library', home / 'ac-library', home / 'kyopro' / 'ac-library',
              Path('/opt/ac-library')]
    for c in cands:
        if (c / 'atcoder' / 'all').is_file():
            return c, False
    stub = BUILD / 'stub-ac-library'
    (stub / 'atcoder').mkdir(parents=True, exist_ok=True)
    f = stub / 'atcoder' / 'all'
    if not f.exists():
        f.write_text('#pragma once\nnamespace atcoder {}\n')
    return stub, True


def ac_library_dir() -> Path:
    """AtCoder Library の場所。無ければ空の atcoder/all だけの stub を作ってそこを返す。"""
    return _ac_library()[0]


def ac_library_is_stub() -> bool:
    return _ac_library()[1]


def warn_flags(cxx) -> list[str]:
    f = ['-Wall', '-Wextra', '-Werror']
    if 'clang' in str(cxx):
        f.append('-Wno-unknown-pragmas')  # acc の `#pragma GCC target/optimize` は clang では未知
    return f


COMPILE_FAILED = 'compile failed: '  # CompileError のメッセージの先頭 (mutate.py が run_all.py の出力からビルド失敗を見分けるのに使う)


class CompileError(Exception):
    """コンパイル失敗。str() にコマンド全体とコンパイラの stderr が入る。"""


@functools.lru_cache(maxsize=None)
def _version(cxx) -> str:
    try:
        r = subprocess.run([cxx, '--version'], capture_output=True, text=True)
        return r.stdout.strip() or r.stderr.strip()
    except OSError as e:
        return f'unavailable: {e}'


@functools.lru_cache(maxsize=None)
def _tree_hash(root: str) -> str:
    h = hashlib.sha256()
    r = Path(root)
    if r.is_dir():
        for p in sorted(r.rglob('*')):
            if p.is_file() and p.suffix in ('.cpp', '.hpp') and 'build' not in p.relative_to(r).parts:
                h.update(str(p.relative_to(r)).encode())
                h.update(p.read_bytes())
    return h.hexdigest()


@functools.lru_cache(maxsize=None)
def _all_files_hash(root: str) -> str:
    """root 以下の全ファイル (拡張子を問わない。ACL の atcoder/all も入る) の相対パスと内容のハッシュ。"""
    h = hashlib.sha256()
    r = Path(root)
    if r.is_dir():
        for p in sorted(r.rglob('*')):
            if p.is_file():
                h.update(str(p.relative_to(r)).encode())
                h.update(b'\0')
                h.update(p.read_bytes())
    return h.hexdigest()


def compile_cpp(source, name, mode='release', cxx='g++', std=None, extra=(), include_dirs=(),
                syntax_only=False):
    """C++ をコンパイルしてバイナリのパスを返す (syntax_only なら None)。

    source: .cpp の Path、または C++ ソースの文字列 (BUILD/src/{name}-{key}.cpp に書く)。
    std: MODES[mode] の -std= を上書き (例 'c++23')。
    キャッシュ鍵はコンパイラ・バージョン・フラグ・ソース・テンプレ全体・check.hpp・include/ 全体・使う AtCoder Library (stub を含む) の内容。
    失敗したら CompileError。並列に呼んでも安全 (一時名に書いて os.replace)。
    """
    flags = list(MODES[mode])
    if std:
        flags = [f'-std={std}' if f.startswith('-std=') else f for f in flags]
    flags += warn_flags(cxx) + ['-I' + str(d) for d in include_dirs] + list(extra)
    (BUILD / 'bin').mkdir(parents=True, exist_ok=True)
    if isinstance(source, Path):
        src_path = source
        text = source.read_text(encoding='utf-8')
    else:
        src_path = None
        text = source
    h = hashlib.sha256()
    for part in (cxx, _version(cxx), '\0'.join(flags), 'syntax' if syntax_only else 'bin', text,
                 _tree_hash(str(templates_dir())), _tree_hash_file(TESTS / 'cpp' / 'check.hpp'),
                 _all_files_hash(str(INCLUDE_DIR)), _all_files_hash(str(ac_library_dir() / 'atcoder'))):
        h.update(part.encode())
        h.update(b'\0')
    key = h.hexdigest()[:12]
    base = f'{name}-{mode}-{os.path.basename(cxx)}-{key}'
    sanitized = any(f.startswith('-fsanitize') for f in flags)
    if src_path is None:  # 文字列ソースは鍵入りのパスへ原子的に書く (同名ジョブの並行実行で上書きし合わない)
        (BUILD / 'src').mkdir(parents=True, exist_ok=True)
        src_path = BUILD / 'src' / f'{name}-{key}.cpp'
        tmp = src_path.with_name(f'.{src_path.name}.{os.getpid()}.{threading_id()}.tmp')
        tmp.write_text(text, encoding='utf-8')
        os.replace(tmp, src_path)
    if syntax_only:
        stamp = BUILD / 'bin' / (base + '.syntax-ok')
        if stamp.exists():
            return None
        cmd = [cxx, *flags, '-fsyntax-only', str(src_path)]
        out = None
    else:
        out = BUILD / 'bin' / base
        _note_build(out, sanitized)
        if out.exists():
            return out
        tmp_out = BUILD / 'bin' / f'.{base}.{os.getpid()}.{threading_id()}.tmp'
        cmd = [cxx, *flags, str(src_path), '-o', str(tmp_out)]
    try:
        r = subprocess.run(cmd, capture_output=True, text=True)
    except OSError as e:
        raise CompileError(f'{" ".join(cmd)}\n{e}') from e
    if r.returncode != 0:
        if out is not None:
            tmp_out.unlink(missing_ok=True)
        raise CompileError(f'{COMPILE_FAILED}{" ".join(cmd)}\n{r.stderr}{r.stdout}')
    if syntax_only:
        stamp.write_text(r.stderr)
        return None
    os.replace(tmp_out, out)
    return out


def threading_id() -> int:
    return threading.get_ident()


# サニタイザ付きでビルドしたバイナリ (compile_cpp が出力先を記録する)。run() はこれで上限の掛け方を変える
_sanitized: set[str] = set()


def _note_build(out: Path, sanitized: bool):
    if sanitized:
        _sanitized.add(str(out))


def is_sanitizer_build(binary) -> bool:
    return str(binary) in _sanitized


@functools.lru_cache(maxsize=None)
def _tree_hash_file(p: Path) -> str:
    return hashlib.sha256(p.read_bytes()).hexdigest() if p.exists() else ''


def compile_many(jobs: list[dict]) -> list:
    """compile_cpp の kwargs の dict のリストを並列に実行。結果は順序どおり、例外は raise せず結果に入れる。"""
    def one(kw):
        try:
            return compile_cpp(**kw)
        except Exception as e:  # noqa: BLE001
            return e
    with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count() or 2) as ex:
        return list(ex.map(one, jobs))


def mem_limit_mb() -> int:
    """テスト用バイナリのメモリ上限 (MB)。AHC_TEST_MEM_LIMIT_MB、既定 4096、0 で無効。"""
    v = os.environ.get('AHC_TEST_MEM_LIMIT_MB', '').strip()
    if not v:
        return 4096
    try:
        n = int(v)
        if n < 0:
            raise ValueError
    except ValueError:
        raise ValueError(f'AHC_TEST_MEM_LIMIT_MB は 0 以上の整数 (MB): {v!r}') from None
    return n


def _with_asan_rss_limit(opts: str, mb: int) -> str:
    """ASAN_OPTIONS に hard_rss_limit_mb を足す (利用者が指定していればそのまま)。"""
    if 'hard_rss_limit_mb' in opts:
        return opts
    return f'{opts}:hard_rss_limit_mb={mb}' if opts else f'hard_rss_limit_mb={mb}'


def run(cmd, input=None, env=None, timeout=60, cwd=None) -> subprocess.CompletedProcess:
    """text モードで実行して stdout/stderr を取る。

    継承した P_* 環境変数は除く (利用者のシェルの設定でテスト結果が変わらないように)。
    ASAN_OPTIONS=detect_leaks=0 などを (未設定なら) 補う。タイムアウトは TimeoutExpired。

    メモリ上限 (mem_limit_mb): compile_cpp で作った通常ビルドのバイナリは、Linux では
    `sh -c 'ulimit -v ...; exec "$0" "$@"'` 越しに実行して仮想メモリを制限する (exec するので pid・
    標準入出力・終了コード・タイムアウトでの kill は直接実行と同じ。preexec_fn はスレッドから呼ぶと
    fork 後にデッドロックしうるので使わない)。ASan は数 TB の仮想アドレス空間を予約するので
    サニタイザ付きには ulimit を掛けず、ASAN_OPTIONS の hard_rss_limit_mb で物理メモリだけを制限する。
    """
    e = {k: v for k, v in os.environ.items() if not k.startswith('P_')}
    e.setdefault('ASAN_OPTIONS', 'detect_leaks=0')
    e.setdefault('UBSAN_OPTIONS', 'print_stacktrace=1:halt_on_error=1')
    for k, v in (env or {}).items():
        e[k] = str(v)
    argv = [str(c) for c in cmd]
    mb = mem_limit_mb()
    if mb > 0:
        e['ASAN_OPTIONS'] = _with_asan_rss_limit(e['ASAN_OPTIONS'], mb)
        is_built = Path(argv[0]).is_absolute() and Path(argv[0]).parent == BUILD / 'bin'
        if (sys.platform.startswith('linux') and is_built and Path(argv[0]).exists()
                and not is_sanitizer_build(argv[0])):
            # ulimit が失敗する (既にもっと低い硬い上限がある等) ときは、その上限のまま実行する
            argv = ['/bin/sh', '-c', f'ulimit -v {mb * 1024} 2>/dev/null; exec "$0" "$@"'] + argv
    return subprocess.run(argv, input=input, env=e, timeout=timeout, cwd=cwd,
                          text=True, capture_output=True)


def acc_head() -> str:
    """acc/cpp/main.cpp の先頭から `// clang-format on` の行 (含む) まで。"""
    p = REPO / 'acc' / 'cpp' / 'main.cpp'
    lines = p.read_text(encoding='utf-8').splitlines(keepends=True)
    for i, ln in enumerate(lines):
        if ln.startswith('// clang-format on'):
            return ''.join(lines[:i + 1])
    raise RuntimeError(f'{p}: "// clang-format on" の行がない')


def _bundle_module():
    p = templates_dir() / 'scripts' / 'bundle.py'
    spec = importlib.util.spec_from_file_location('ahc_bundle', p)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def bundle(path, acc=True) -> str:
    """templates/scripts/bundle.py の bundle_text を呼ぶ。acc=True なら acc の main.cpp の頭を付ける。"""
    return _bundle_module().bundle_text(
        path, acc=REPO / 'acc' / 'cpp' / 'main.cpp' if acc else None)


def acc_include_flags() -> list[str]:
    return ['-isystem', str(ac_library_dir()), '-isystem', str(INCLUDE_DIR)]
