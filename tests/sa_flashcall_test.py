#!/usr/bin/env python3
"""(Overfall FM) No direct call from the flash into RAM code: a function without OFS_FN/SA_RAM (in the flash) may not
call an static OFS_FN/SA_RAM function that is not always_inline, itself or through the inline helpers it pulls in. The
linker cannot reach RAM from the flash with a call ("relocation truncated to fit ... LONG_JUMP"), and only CI links:
this catches it before a push. A call through OFS_FAR/SA_FAR/DRUM_FAR (a pointer) is fine and not seen here.
  python3 tests/sa_flashcall_test.py"""
import glob
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
src = "\n".join(p.read_text() for p in sorted((ROOT / "firmware" / "src").glob("*.c")))
src = re.sub(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|//[^\n]*|/\*.*?\*/',     # (comments and strings out, in
             lambda m: '""' if m.group(0)[0] in "\"'" else " ", src, flags=re.S)        # one pass: a "/*" in either)
src = re.sub(r"__attribute__\(\((\w+)\)\)", r"ATTR_\1", src)       # (so a header's parentheses don't fool the parse)
KEY = {"if", "for", "while", "switch", "return", "sizeof", "defined"}
defs = {}
for m in re.finditer(r"^([A-Za-z_][^\n;{}=#]*?)\b(\w+)\s*\(([^;{}]*?)\)\s*\{", src, re.M):
    hdr, name = m.group(1), m.group(2)
    if name in KEY or "typedef" in hdr or "struct" in hdr.split()[:1]:
        continue
    i, d = m.end() - 1, 0
    for j in range(i, len(src)):
        d += src[j] == "{"
        d -= src[j] == "}"
        if d == 0:
            break
    defs.setdefault(name, (hdr, src[i:j]))


def kind(n):
    h = defs[n][0]
    if "OFS_FN" in h or "SA_RAM" in h:
        if "always_inline" in h:
            return "raminl"
        return "ram" if "static" in h else "far"         # (an extern one is called the long way: it links)
    return "inl" if re.search(r"\binline\b", h) else "flash"   # (not ATTR_noinline)


def calls(n):
    return set(re.findall(r"(?<![\w.>])(\w+)\s*\(", defs[n][1]))


bad = []
for n in defs:
    if kind(n) != "flash":
        continue
    seen, todo = set(), [(n, [n])]
    while todo:
        f, path = todo.pop()
        for c in calls(f):
            if c not in defs or c in seen or c == f:
                continue
            seen.add(c)
            k = kind(c)
            if k == "ram":
                bad.append(" -> ".join(path + [c]))
            elif k in ("raminl", "inl"):
                todo.append((c, path + [c]))
for b in sorted(bad):
    print("sa_flashcall: flash calls RAM:", b)
print(f"sa_flashcall: {len(defs)} functions, {len(bad)} flash-to-RAM calls" + ("" if bad else ", all passed"))
sys.exit(1 if bad else 0)
