#!/usr/bin/env python3
"""Overfall FM's own unifdef: the #if blocks decided by its fixed build flags resolved in place (the branch taken kept,
the other gone, the directives gone); every other #if left as it is. An #elif it cannot resolve cleanly: the file is
left alone and named. Usage: sa_unifdef.py [--check] FILE ...   (--check: name the files it would change)"""
import re
import sys

FIXED = {"FELUCCA_SARDINE": 1, "FELUCCA_SLICE": 0, "FELUCCA_FM4": 0, "FELUCCA_ADPCM": 0, "FELUCCA_CDC": 0}
DIRECTIVE = re.compile(r"^\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)$")


def cond_value(kind, text):
    """1 / 0 when the condition rests on the fixed flags only, else None"""
    text = re.sub(r"/\*.*?\*/|//.*$", " ", text).strip()
    if kind in ("ifdef", "ifndef"):
        return None                          # (#ifndef FELUCCA_X: the defaults themselves; left)
    toks = re.findall(r"[A-Za-z_]\w*|\d+u?|&&|\|\||==|!=|>=|<=|[()!<>+\-*]", text)
    if not toks or "".join(toks).replace(" ", "") != re.sub(r"\s+", "", text).replace("u", "") and False:
        return None
    out = []
    for t in toks:
        if t in FIXED:
            out.append(str(FIXED[t]))
        elif t == "defined":
            return None
        elif re.fullmatch(r"[A-Za-z_]\w*", t):
            return None                      # a flag not fixed: left
        elif re.fullmatch(r"\d+u?", t):
            out.append(t.rstrip("u"))
        else:
            out.append({"&&": " and ", "||": " or ", "!": " not "}.get(t, t))
    if re.sub(r"\s+", "", "".join(toks)) != re.sub(r"\s+", "", text):
        return None                          # (something not tokenised: left)
    try:
        return 1 if eval("".join(out), {}, {}) else 0
    except Exception:
        return None


def process(lines):
    out, stack = [], []                      # frame: [mode, taken]  mode 'K' known, 'U' unknown
    def live():
        return all(f[2] for f in stack)
    for ln in lines:
        m = DIRECTIVE.match(ln)
        if not m:
            if live():
                out.append(ln)
            continue
        kind, rest = m.groups()
        if kind in ("if", "ifdef", "ifndef"):
            v = cond_value(kind, rest) if live() else None
            if not live():
                stack.append(["D", False, False])          # (inside a dropped branch: dropped whole)
            elif v is None:
                stack.append(["U", False, True])
                out.append(ln)
            else:
                stack.append(["K", bool(v), bool(v)])
        elif kind == "elif":
            if not stack:
                raise ValueError("#elif without #if")
            f = stack[-1]
            if f[0] == "D":
                continue
            v = cond_value("if", rest)
            if f[0] == "U":
                if v is not None:
                    raise ValueError("a fixed #elif after an open #if")
                out.append(ln)
                continue
            if v is None:
                raise ValueError("an open #elif after a fixed #if")
            f[2] = (not f[1]) and bool(v)
            f[1] = f[1] or bool(v)
        elif kind == "else":
            f = stack[-1]
            if f[0] == "D":
                continue
            if f[0] == "U":
                out.append(ln)
                continue
            f[2] = not f[1]
            f[1] = True
        else:                                          # endif
            f = stack.pop()
            if f[0] == "U":
                out.append(ln)
    if stack:
        raise ValueError("#if without #endif")
    return out


def main():
    check = "--check" in sys.argv
    for path in [a for a in sys.argv[1:] if a != "--check"]:
        src = open(path, encoding="utf-8", errors="surrogateescape").read().split("\n")
        try:
            new = process(src)
        except ValueError as e:
            print(f"{path}: left alone ({e})")
            continue
        if new != src:
            print(f"{path}: {len(src) - len(new)} lines out")
            if not check:
                open(path, "w", encoding="utf-8", errors="surrogateescape").write("\n".join(new))


if __name__ == "__main__":
    main()
