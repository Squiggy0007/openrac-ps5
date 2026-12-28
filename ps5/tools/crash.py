#!/usr/bin/env python3
"""crash.py LLVM-PIE.ELF CRASH.TXT: names for the places in a crash report."""
import bisect, re, subprocess, sys
nm = subprocess.run(['llvm-nm-18', '-C', '--defined-only', sys.argv[1]], capture_output=True, text=True).stdout
syms = sorted((int(l.split(' ', 2)[0], 16), l.split(' ', 2)[2]) for l in nm.splitlines() if l.split(' ', 2)[1] in 'tTwW')
keys = [a for a, _ in syms]
main = next(a for a, n in syms if n == 'main')
for l in open(sys.argv[2]):
    m = re.match(r'(rip-main|call) (0x[0-9a-f]+)', l)
    if not m: print(l.rstrip()); continue
    at = (int(m.group(2), 16) + main) & (2**64 - 1); i = bisect.bisect_right(keys, at) - 1
    print(m.group(1), hex(at), syms[i][1][:150] + '+' + hex(at - keys[i]) if i >= 0 else '?')
