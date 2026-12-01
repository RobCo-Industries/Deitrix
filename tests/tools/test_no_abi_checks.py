"""No source file compares the kernel's ABI version. Run by make tools-test.

Every kernel that loads this ROM has every call of its SDK. What a device
may lack is in hw_flags, so the code reads those bits and no ABI number.
"""

import os
import re
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DIRS = ("src", "holotapes")
CHECK = re.compile(r"DX_ABI_|abi_version\s*(<|>|==|!=)")


def matches(pattern):
    hits = []
    for top in DIRS:
        for folder, _, files in os.walk(os.path.join(ROOT, top)):
            for name in sorted(files):
                if not name.endswith((".c", ".h")):
                    continue
                path = os.path.join(folder, name)
                with open(path, encoding="utf-8", errors="replace") as f:
                    for n, line in enumerate(f, 1):
                        if pattern.search(line):
                            rel = os.path.relpath(path, ROOT)
                            hits.append("%s:%d: %s" % (rel, n, line.rstrip()))
    return hits


class NoAbiChecks(unittest.TestCase):
    def test_no_source_compares_the_abi_version(self):
        hits = matches(CHECK)
        for hit in hits:
            print(hit)
        self.assertEqual(hits, [], "\n" + "\n".join(hits))


if __name__ == "__main__":
    unittest.main()
