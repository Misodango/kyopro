"""元のテンプレート (ahc/sa.cpp, beam.cpp, chokudai.cpp) の検査: `bash ahc/check.sh` が通ること。

check.sh は acc の main.cpp に各テンプレを貼って (-Wall -Wextra -Werror, -DLOCAL) release と sanitize で
ビルドして走らせ、check_anytime.py も実行する。本物の AtCoder Library が要る (stub では通らない)。
"""
import unittest

import common


class OriginalTemplatesTest(unittest.TestCase):
    @unittest.skipIf(common.quick(), 'quick: 重いので省く')
    @unittest.skipIf(common.ac_library_is_stub(), 'AtCoder Library が無い (stub)')
    def test_check_sh(self):
        # check.sh は ROOT/ac-library を決め打ちで見る。
        if not (common.REPO / 'ac-library' / 'atcoder' / 'all').is_file():
            self.skipTest(f'{common.REPO / "ac-library"} が無い (check.sh が見る場所)')
        r = common.run(['bash', common.AHC / 'check.sh'], timeout=900, cwd=common.REPO)
        tail = '\n'.join((r.stdout + r.stderr).splitlines()[-60:])
        self.assertEqual(r.returncode, 0, f'check.sh failed:\n{tail}')
        self.assertIn('check: ALL OK', r.stdout, tail)


if __name__ == '__main__':
    unittest.main()
