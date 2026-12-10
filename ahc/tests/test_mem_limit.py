"""common.run() のメモリ上限 (AHC_TEST_MEM_LIMIT_MB) のテスト。

通常ビルドは `sh -c 'ulimit -v ...; exec ...'` 越しに実行して仮想メモリを制限し、
サニタイザ付きビルドは ulimit を掛けず ASAN_OPTIONS の hard_rss_limit_mb で制限する。
どちらでも stdin / stdout / 終了コード / タイムアウトは直接実行と同じでなければならない。
"""
import os
import subprocess
import sys
import time
import unittest
from unittest import mock

import common

PROG = r'''
#include <sys/resource.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <new>
#include <string>
#include <unistd.h>
int main(int argc, char** argv) {
    std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "rlimit") {
        rlimit r;
        getrlimit(RLIMIT_AS, &r);
        std::printf("%lld\n", r.rlim_cur == RLIM_INFINITY ? -1LL : static_cast<long long>(r.rlim_cur));
        const char* o = std::getenv("ASAN_OPTIONS");
        std::printf("%s\n", o ? o : "");
        return 0;
    }
    if (mode == "alloc") {  // 64 MB ずつ、触りながら確保し続ける (上限で bad_alloc か ASan の rss 上限)
        std::size_t mb = 0;
        try {
            for (;;) {
                char* p = new char[64 << 20];
                std::memset(p, 1, 64 << 20);
                mb += 64;
                if (mb > 3000) { std::puts("no limit"); return 9; }
            }
        } catch (const std::bad_alloc&) {
            std::printf("bad_alloc after %zu MB\n", mb);
            return 7;
        }
    }
    if (mode == "sleep") {  // 自分の pid を (バッファに残さず) 出してから寝る。テストは他の実行と区別するのにこれを使う
        std::printf("%d\n", static_cast<int>(getpid()));
        std::fflush(stdout);
        sleep(30);
        return 0;
    }
    if (mode == "exit3") return 3;
    std::string line;
    std::getline(std::cin, line);
    std::printf("got %s\n", line.c_str());
    std::fprintf(stderr, "err\n");
    return 0;
}
'''


class MemLimit(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rel, cls.san = common.compile_many([
            dict(source=PROG, name='memlimit_prog', mode='release', cxx='g++'),
            dict(source=PROG, name='memlimit_prog', mode='sanitize', cxx='g++')])
        for b in (cls.rel, cls.san):
            if isinstance(b, Exception):
                raise b

    def run_with(self, limit, binary, *args, asan=None, **kw):
        with mock.patch.dict(os.environ):
            if limit is None:
                os.environ.pop('AHC_TEST_MEM_LIMIT_MB', None)
            else:
                os.environ['AHC_TEST_MEM_LIMIT_MB'] = limit
            if asan is None:
                os.environ.pop('ASAN_OPTIONS', None)
            else:
                os.environ['ASAN_OPTIONS'] = asan
            return common.run([binary, *args], **kw)

    def test_default_limit_is_4096_mb_on_plain_build(self):
        r = self.run_with(None, self.rel, 'rlimit')
        self.assertEqual(r.returncode, 0, r.stderr)
        want = 4096 * 1024 * 1024 if sys.platform.startswith('linux') else None
        if want:
            self.assertEqual(int(r.stdout.split()[0]), want)

    def test_zero_disables(self):
        r = self.run_with('0', self.rel, 'rlimit')
        self.assertEqual(r.stdout.split()[0], '-1')
        r = self.run_with('0', self.san, 'rlimit')
        self.assertNotIn('hard_rss_limit_mb', r.stdout)

    def test_custom_limit(self):
        if not sys.platform.startswith('linux'):
            self.skipTest('Linux only')
        r = self.run_with('512', self.rel, 'rlimit')
        self.assertEqual(int(r.stdout.split()[0]), 512 * 1024 * 1024)

    def test_sanitizer_build_gets_no_address_space_limit(self):
        r = self.run_with('512', self.san, 'rlimit')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.split()[0], '-1')  # ASan が数 TB を予約するので ulimit -v は掛けない
        self.assertIn('detect_leaks=0', r.stdout)
        self.assertIn('hard_rss_limit_mb=512', r.stdout)

    def test_asan_options_appended_not_replaced(self):
        r = self.run_with('512', self.san, 'rlimit', asan='detect_leaks=1:abort_on_error=0')
        self.assertIn('detect_leaks=1:abort_on_error=0:hard_rss_limit_mb=512', r.stdout)

    def test_user_hard_rss_limit_is_kept(self):
        r = self.run_with('512', self.san, 'rlimit', asan='hard_rss_limit_mb=999')
        self.assertIn('hard_rss_limit_mb=999', r.stdout)
        self.assertNotIn('hard_rss_limit_mb=512', r.stdout)

    def test_invalid_value_is_an_error(self):
        with mock.patch.dict(os.environ, {'AHC_TEST_MEM_LIMIT_MB': 'abc'}):
            with self.assertRaises(ValueError):
                common.mem_limit_mb()

    def test_plain_build_stops_at_the_limit(self):
        if not sys.platform.startswith('linux'):
            self.skipTest('Linux only')
        r = self.run_with('300', self.rel, 'alloc')
        self.assertEqual(r.returncode, 7, r.stdout + r.stderr)
        self.assertIn('bad_alloc', r.stdout)

    def test_sanitizer_build_stops_at_the_rss_limit(self):
        r = self.run_with('300', self.san, 'alloc')
        self.assertNotIn(r.returncode, (0, 9), r.stdout + r.stderr)
        self.assertIn('hard rss limit', r.stderr.lower() + r.stdout.lower())

    def test_stdin_stdout_stderr_and_exit_status_pass_through(self):
        r = self.run_with(None, self.rel, input='hello\n')
        self.assertEqual((r.returncode, r.stdout, r.stderr), (0, 'got hello\n', 'err\n'))
        self.assertEqual(self.run_with(None, self.rel, 'exit3').returncode, 3)
        self.assertEqual(self.run_with(None, self.san, 'exit3').returncode, 3)

    def test_timeout_still_kills_the_binary(self):
        t0 = time.time()
        with self.assertRaises(subprocess.TimeoutExpired) as cm:
            self.run_with(None, self.rel, 'sleep', timeout=2)
        self.assertLess(time.time() - t0, 10)
        # sh ではなく exec 後のバイナリそのものが殺されるので、sleep が残らない。
        # pgrep -f では別の実行中の同名プロセスに当たるので、バイナリ自身が出した pid だけを確かめる
        out = cm.exception.stdout
        out = out.decode() if isinstance(out, bytes) else (out or '')
        self.assertTrue(out.strip(), '子が pid を出す前に打ち切られた')
        pid = int(out.split()[0])
        for _ in range(50):  # kill 直後は消えるまで少しかかりうる
            try:
                os.kill(pid, 0)
            except ProcessLookupError:
                break
            time.sleep(0.1)
        else:
            os.kill(pid, 9)  # 後始末 (他のテストに残さない)
            self.fail(f'タイムアウト後も pid {pid} が生きている')

    def test_missing_binary_still_raises_oserror(self):
        with self.assertRaises(OSError):
            common.run([str(common.BUILD / 'bin' / 'no_such_binary')])

    def test_non_built_commands_are_not_wrapped(self):
        r = common.run([sys.executable, '-c', 'import resource;print(resource.getrlimit(resource.RLIMIT_AS)[0])'])
        import resource  # Linux 専用のモジュール
        # RLIM_INFINITY の表示は Python の版で -1 と 2**64-1 に分かれる (3.15.2 は後者)
        self.assertEqual(int(r.stdout), resource.RLIM_INFINITY)


if __name__ == '__main__':
    unittest.main()
