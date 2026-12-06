#!/usr/bin/env python3
"""(clean-up tool) Pull what is still used out of a set of C files: the files flattened (their local #includes of .c
files expanded), cut into top-level pieces (a function, a declaration, a #define, a top-level #if block), and the
pieces that define the names asked for, and everything those name in turn, kept in their order.
Usage: sa_extract.py OUT.c NAMES_FILE SRC.c ...    (NAMES_FILE: one name a line)"""
import os
import re
import sys

ID = re.compile(r"[A-Za-z_]\w*")
KEYWORDS = set("""auto break case char const continue default do double else enum extern float for goto if inline int long
register restrict return short signed sizeof static struct switch typedef union unsigned void volatile while
uint8_t uint16_t uint32_t int8_t int16_t int32_t int64_t uint64_t bool true false __attribute__ defined""".split())


def flatten(path, seen):
    out = []
    for ln in open(path, encoding="utf-8", errors="surrogateescape").read().split("\n"):
        m = re.match(r'\s*#\s*include\s+"([^"]+\.c)"', ln)
        p = os.path.join(os.path.dirname(path), m.group(1)) if m else None
        if p and os.path.exists(p):
            if p not in seen:
                seen.add(p)
                out += flatten(p, seen)
            continue
        out.append(ln)
    return out


def strip(text):
    """comments and strings blanked (same length), for scanning"""
    def blank(m):
        return re.sub(r"[^\n]", " ", m.group(0))
    return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', blank, text, flags=re.S)


def pieces(lines, blank=False):
    """top-level pieces: (text, code) with code the comment-free text"""
    text = "\n".join(lines)
    code = strip(text)
    spans = [(m.start(), m.end()) for m in re.finditer(r"/\*.*?\*/", text, re.S)]

    def eol(e):
        """the line's end at e, past a comment that runs on from it"""
        for a, z in spans:
            if a < e < z:
                f = code.find("\n", z)
                return len(code) if f < 0 else f
        return e
    res, start, depth, i, n = [], 0, 0, 0, len(code)
    pp_depth = 0
    line_start = True
    while i < n:
        c = code[i]
        if line_start and depth == 0:
            j = i
            while j < n and code[j] in " \t":
                j += 1
            if j < n and code[j] == "#":
                e = j
                while True:                                 # a directive, with its continuations
                    e = code.find("\n", e)
                    if e < 0:
                        e = n
                        break
                    if code[e - 1] != "\\":
                        e = eol(e)
                        break
                    e += 1
                d = code[j:e]
                if re.match(r"#\s*if", d):
                    pp_depth += 1
                elif re.match(r"#\s*endif", d):
                    pp_depth -= 1
                if pp_depth == 0:
                    if code[start:j].strip() == "" or True:
                        res.append((start, e))
                        start = e
                i = e
                continue
        line_start = c == "\n"
        if c in "{(":
            depth += 1
        elif c in "})":
            depth -= 1
            if depth == 0 and c == "}" and pp_depth == 0:
                k = i + 1
                while k < n and code[k] in " \t":
                    k += 1
                if k < n and code[k] in ";,=":            # (a struct or an initialiser: its ; ends it)
                    pass
                elif k >= n or code[k] == "\n":           # (a body closed at the line's end: the piece ends)
                    e = code.find("\n", i)
                    e = eol(n if e < 0 else e)
                    res.append((start, e))
                    start = e
        elif c == ";" and depth == 0 and pp_depth == 0:
            e = code.find("\n", i)
            e = eol(n if e < 0 else e)
            res.append((start, e))
            start = e
        i += 1
    if start < n:
        res.append((start, n))
    return [(text[a:b], code[a:b]) for a, b in res if blank or text[a:b].strip()]


def defines(code):
    c = re.sub(r"__attribute__\s*\(\((?:[^()]|\([^()]*\))*\)\)", " ", code.strip())
    names = set()
    m = re.match(r"#\s*define\s+(\w+)", c)
    if m:
        return {m.group(1)}
    if c.startswith("#"):
        for m in re.finditer(r"#\s*define\s+(\w+)", c):
            names.add(m.group(1))
        body = re.sub(r"^\s*#.*$", "", c, flags=re.M)
        for p in pieces(body.split("\n")) if body.strip() else []:
            names |= defines(p[1])
        return names
    flat = re.sub(r"\{[^{}]*\}", lambda m: "{" + " " * (len(m.group(0)) - 2) + "}" if False else m.group(0), c)
    head = c.split("{")[0] if re.search(r"\)\s*(__attribute__\s*\(\(.*?\)\)\s*)?\{", c) else None
    if head is not None and not re.match(r"\s*(typedef|struct|enum|union)\b", c) and "=" not in head:
        m = re.search(r"(\w+)\s*\([^()]*(\([^()]*\)[^()]*)*\)\s*(__attribute__.*)?$", head.strip(), re.S)
        if m:
            return {m.group(1)}
    for m in re.finditer(r"\benum\b[^{]*\{([^}]*)\}", c, re.S):
        for e in m.group(1).split(","):
            mm = re.match(r"\s*(\w+)", e)
            if mm:
                names.add(mm.group(1))
    m = re.match(r"\s*typedef\b.*?(\w+)\s*(\[[^\]]*\])?\s*;\s*$", c, re.S)
    if m:
        names.add(m.group(1))
    m = re.match(r"\s*(?:struct|union|enum)\s+(\w+)\s*\{", c)
    if m:
        names.add(m.group(1))
    if not c.startswith("typedef"):
        top = re.sub(r"\{.*\}", "{}", c, flags=re.S)       # (initialisers and bodies out)
        top = re.sub(r"=[^,;]*", "", top)
        top = re.sub(r"\([^()]*\)", "()", top)
        for part in re.split(r",", top):
            ms = re.findall(r"(\w+)\s*(?:\[[^\]]*\])*\s*(?:\(\))?\s*;?\s*$", part.strip())
            if ms and ms[-1] not in KEYWORDS:
                names.add(ms[-1])
    return names - KEYWORDS


def main():
    out, names_file, srcs = sys.argv[1], sys.argv[2], sys.argv[3:]
    want = set(open(names_file).read().split())
    lines, seen = [], set()
    for s in srcs:
        seen.add(s)
        lines += flatten(s, seen)
    ps = pieces(lines)
    defs = [defines(c) for _, c in ps]
    refs = [set(ID.findall(c)) for _, c in ps]
    keep, todo = set(), set(want)
    while todo:
        nm = todo.pop()
        for k, d in enumerate(defs):
            if nm in d and k not in keep:
                keep.add(k)
                todo |= refs[k] - KEYWORDS
    with open(out, "w") as f:
        for k in sorted(keep):
            f.write(ps[k][0].rstrip() + "\n")
    print(f"{out}: {len(keep)} of {len(ps)} pieces")


if __name__ == "__main__":
    main()
