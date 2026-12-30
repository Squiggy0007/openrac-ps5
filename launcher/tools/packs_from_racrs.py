#!/usr/bin/env python3
"""Brings the archive reader of the RAC-RS launcher over: packs_from_racrs.py RAC-RS-PS5/launcher

Its list of packs and its switch file (mods/active.txt) are RAC-RS's own and stay there; OpenRAC's side is
src/texture_packs.cpp. SPDX-License-Identifier: GPL-3.0-or-later"""
import re
import shutil
import sys
from pathlib import Path

there, here = Path(sys.argv[1]).resolve(), Path(__file__).resolve().parent.parent
text = (there / "src/packs.cpp").read_text()


def once(pattern, new):
    global text
    text, n = re.subn(pattern, lambda _: new, text, count=1, flags=re.S)
    if n != 1:
        sys.exit(f"packs.cpp changed: {pattern!r} is not there")


once(r"// ---- mods/active\.txt.*?(?=int install\()", "}  // namespace\n\n")
once(r"int install\(const Paths& paths, const std::string& game, const std::string& archive,",
     "int install(const std::string& dir, const std::string& game, const std::string& archive, std::string& made,")
once(r"const std::string dir = mods\(paths, game\), file = ", "const std::string file = ")
once(r"if \(!set_on\(paths, game, id, true, error\)\) fail\(error\);", "made = id;")
once(r"std::string plain\([^\n]*\n", "")
once(r'#include "jobs\.h"\n', '#include "jobs.h"\n#include "library.h"\n')
(here / "src/packs.cpp").write_text(text.replace("launcher-total: ", "openrac-total: ").replace("launcher-copied: ", "openrac-copied: "))
shutil.rmtree(here / "third_party/lzma", ignore_errors=True)
shutil.copytree(there / "third_party/lzma", here / "third_party/lzma")
