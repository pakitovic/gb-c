#!/usr/bin/env python3
"""The rules of AGENTS.md a script can check, on the C of src/ and include/.

  python3 tools/checks/code_rules.py [--root DIR]

Each check reads the source with its comments and string literals blanked
out (so a rule named in prose is not a breach), but for the HACK check,
which reads the comments. Findings print as path:line: [rule] message and
exit 1; a clean tree exits 0.

  portability  rule 1: no GNU extensions in src/ or include/: statement
               expressions "({", typeof, __typeof__, and __attribute__
               outside a preprocessor conditional that gives a fallback.
  endianness   rule 4: no type-punned load such as *(uint16_t *)p in the
               core or the public headers.
  global-state rule 5: no object at file scope in src/core/ that is not
               const: everything lives in gb_core_t.
  malloc       rule 6: no malloc, calloc, realloc, aligned_alloc or free
               in src/core/.
  platform     rule 7: src/core/ includes only the C library headers that
               need no platform (the freestanding ones, string.h and
               assert.h) and its own quoted headers.
  hacks        anti-hack rule 8: every HACK: comment in src/ sits inside a
               #ifdef GB_HACKS (or #if defined(GB_HACKS)) region.

A false positive is silenced at its line with "gb-rules: allow <rule>"
in a comment and the reason beside it.
"""

import argparse
import os
import re
import subprocess
import sys
from typing import List, NamedTuple, Tuple

CORE = "src/core/"
PUBLIC = "include/"

# The C library headers that need no platform: C17's freestanding ones
# (5.1.2.1, 4p6), with string.h for memcpy/memset and assert.h.
CORE_HEADERS = frozenset((
    "assert.h", "float.h", "iso646.h", "limits.h", "stdalign.h",
    "stdarg.h", "stdbool.h", "stddef.h", "stdint.h", "stdnoreturn.h",
    "string.h",
))


class Finding(NamedTuple):
    path: str
    line: int
    rule: str
    message: str

    def __str__(self) -> str:
        return f"{self.path}:{self.line}: [{self.rule}] {self.message}"


def blank(text: str) -> str:
    """The text with comments and string and character literals replaced
    by spaces, newlines kept, so offsets and line numbers still hold."""
    out = list(text)
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("/*", i):
            end = text.find("*/", i + 2)
            end = n if end < 0 else end + 2
        elif text.startswith("//", i):
            end = text.find("\n", i)
            end = n if end < 0 else end
        elif c in "\"'":
            end = i + 1
            while end < n and text[end] != c and text[end] != "\n":
                end += 2 if text[end] == "\\" else 1
            end = min(end + 1, n)
            # Keep the quotes, so `#include "x.h"` still reads as one.
            for j in range(i + 1, end - 1):
                if out[j] != "\n":
                    out[j] = " "
            i = end
            continue
        else:
            i += 1
            continue
        for j in range(i, end):
            if out[j] != "\n":
                out[j] = " "
        i = end
    return "".join(out)


def line_of(text: str, offset: int) -> int:
    return text.count("\n", 0, offset) + 1


def allowed(raw_lines: List[str], line: int, rule: str) -> bool:
    return f"gb-rules: allow {rule}" in raw_lines[line - 1]


GNU = re.compile(r"\(\s*\{|\b__typeof__\b|\btypeof\b")
ATTRIBUTE = re.compile(r"\b__attribute__\b")
CONDITIONAL = re.compile(r"^\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b")
PUN = re.compile(
    r"\*\s*\(\s*(?:const\s+|volatile\s+)*"
    r"(?:u?int(?:8|16|32|64)_t|unsigned|signed|short|long|int|char)"
    r"(?:\s+(?:const|volatile))*\s*\*\s*\)")
ALLOC = re.compile(r"\b(malloc|calloc|realloc|aligned_alloc|free)\s*\(")
INCLUDE = re.compile(r"^\s*#\s*include\s*([<\"])([^>\"]*)[>\"]", re.M)


def conditional_depth(code: str) -> List[int]:
    """For each line (1-based index), how many #if regions enclose it."""
    depth, out = 0, [0]
    for line in code.split("\n"):
        m = CONDITIONAL.match(line)
        if m and m.group(1) == "endif":
            depth = max(depth - 1, 0)
        out.append(depth)
        if m and m.group(1) in ("if", "ifdef", "ifndef"):
            depth += 1
    return out


def check_portability(path: str, code: str) -> List[Finding]:
    found = []
    for m in GNU.finditer(code):
        found.append(Finding(path, line_of(code, m.start()), "portability",
                             f"GNU extension {m.group(0)!r} (AGENTS.md, "
                             "rule 1)"))
    depth = conditional_depth(code)
    for m in ATTRIBUTE.finditer(code):
        line = line_of(code, m.start())
        if depth[line] == 0:
            found.append(Finding(path, line, "portability",
                                 "__attribute__ outside an #if with a "
                                 "portable fallback (AGENTS.md, rule 1)"))
    return found


def check_endianness(path: str, code: str) -> List[Finding]:
    return [Finding(path, line_of(code, m.start()), "endianness",
                    f"type-punned load {' '.join(m.group(0).split())!r}; "
                    "read byte by byte (AGENTS.md, rule 4)")
            for m in PUN.finditer(code)]


def check_malloc(path: str, code: str) -> List[Finding]:
    return [Finding(path, line_of(code, m.start()), "malloc",
                    f"{m.group(1)}() in the core; the frontend allocates "
                    "(AGENTS.md, rule 6)")
            for m in ALLOC.finditer(code)]


def check_platform(path: str, code: str) -> List[Finding]:
    found = []
    for m in INCLUDE.finditer(code):
        if m.group(1) == "<" and m.group(2) not in CORE_HEADERS:
            found.append(Finding(path, line_of(code, m.start()), "platform",
                                 f"<{m.group(2)}> in the core, which knows "
                                 "nothing of the platform (AGENTS.md, "
                                 "rule 7)"))
    return found


def top_level(code: str) -> List[Tuple[int, str]]:
    """The declarations at file scope that end in ';', with the offset
    each starts at: what is left once preprocessor lines and the bodies
    of functions and initialisers are skipped."""
    lines = code.split("\n")
    code = "\n".join(" " * len(ln) if ln.lstrip().startswith("#") else ln
                     for ln in lines)
    out: List[Tuple[int, str]] = []
    depth, start, opened = 0, 0, 0
    for i, c in enumerate(code):
        if c == "{":
            if depth == 0:
                opened = i
            depth += 1
        elif c == "}":
            depth -= 1
            # A function's body ends the function, with no ';' after it:
            # its brace follows the parameters' ')'.
            if depth == 0 and code[start:opened].rstrip().endswith(")"):
                start = i + 1
        elif c == ";" and depth == 0:
            out.append((start, code[start:i]))
            start = i + 1
    return out


def flatten(text: str) -> str:
    """The declaration with each braced part emptied: `{...}` -> `{}`."""
    out, depth = [], 0
    for c in text:
        if c == "}":
            depth -= 1
        if depth == 0:
            out.append(c)
        if c == "{":
            depth += 1
    return "".join(out)


STATIC = re.compile(r"static\b")
OBJECT_FREE = re.compile(r"^\s*(typedef|_Static_assert|static_assert)\b")


def check_global_state(path: str, code: str) -> List[Finding]:
    found = []
    for start, decl in top_level(code):
        text = " ".join(flatten(decl).split())
        if not text or OBJECT_FREE.match(text):
            continue
        head = text.split("=", 1)[0]
        # A function's prototype: its name is followed by its parameters.
        # A bare struct, union or enum declaration declares no object.
        if "(" in head and not re.search(r"\(\s*\*", head):
            continue
        if re.fullmatch(r"(struct|union|enum)(\s+\w+)?\s*(\{\})?\s*",
                        head):
            continue
        if re.search(r"\bconst\b", head):
            continue
        offset = start + len(decl) - len(decl.lstrip())
        found.append(Finding(path, line_of(code, offset), "global-state",
                             f"object at file scope: {head.strip()!r}; "
                             "state lives in gb_core_t (AGENTS.md, "
                             "rule 5)"))
    # A static object inside a function outlives the call just as one at
    # file scope does.
    depth = 0
    for i, c in enumerate(code):
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
        elif depth > 0 and c == "s" and STATIC.match(code, i) and (
                i == 0 or not (code[i - 1].isalnum() or code[i - 1] == "_")):
            end = code.find(";", i)
            decl = flatten(code[i:end if end >= 0 else len(code)])
            if not re.search(r"\bconst\b", decl.split("=", 1)[0]):
                found.append(Finding(path, line_of(code, i), "global-state",
                                     "static object in a function; state "
                                     "lives in gb_core_t (AGENTS.md, "
                                     "rule 5)"))
    return found


HACK_IF = re.compile(
    r"^\s*#\s*(?:ifdef\s+GB_HACKS\b|if\b.*\bdefined\s*\(?\s*GB_HACKS\b)")


def check_hacks(path: str, raw: str) -> List[Finding]:
    """HACK: comments only inside a GB_HACKS region, read on the raw text
    (comments included), tracking the #if stack."""
    found = []
    stack: List[bool] = []
    for number, line in enumerate(raw.split("\n"), start=1):
        m = CONDITIONAL.match(line)
        if m:
            kind = m.group(1)
            if kind in ("if", "ifdef", "ifndef"):
                stack.append(bool(HACK_IF.match(line)))
            elif kind == "endif" and stack:
                stack.pop()
            elif kind in ("else", "elif") and stack:
                # The other branch of a GB_HACKS test is the build without
                # the hacks.
                stack[-1] = False
            continue
        if "HACK:" in line and not any(stack):
            found.append(Finding(path, number, "hacks",
                                 "HACK: outside #ifdef GB_HACKS (AGENTS.md, "
                                 "anti-hack rule 8)"))
    return found


def check_file(path: str, raw: str) -> List[Finding]:
    code = blank(raw)
    found: List[Finding] = []
    in_core = path.startswith(CORE)
    if path.startswith(("src/", PUBLIC)):
        found += check_portability(path, code)
        found += check_hacks(path, raw)
    if in_core or path.startswith(PUBLIC):
        found += check_endianness(path, code)
    if in_core:
        found += check_malloc(path, code)
        found += check_platform(path, code)
        found += check_global_state(path, code)
    raw_lines = raw.split("\n")
    return [f for f in found if not allowed(raw_lines, f.line, f.rule)]


def tracked_files(root: str) -> List[str]:
    out = subprocess.run(["git", "ls-files", "-z", "--", "src/", PUBLIC],
                         cwd=root, check=True, capture_output=True).stdout
    return [p for p in out.decode().split("\0")
            if p.endswith((".c", ".h"))]


def main(argv: List[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".",
                        help="the repository's root (default: .)")
    args = parser.parse_args(argv)
    found: List[Finding] = []
    for path in tracked_files(args.root):
        with open(os.path.join(args.root, path), encoding="utf-8") as f:
            found += check_file(path, f.read())
    for f in found:
        print(f, file=sys.stderr)
    print(f"code rules: {len(found)} finding(s)")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
