#!/usr/bin/env python3
"""The rules of AGENTS.md a script can check, on the C of src/ and include/.

  python3 tools/checks/code_rules.py [--root DIR]

Each check reads the source with its comments and string literals blanked
out (so a rule named in prose is not a breach), but for the HACK check,
which reads the comments. Findings print as path:line: [rule] message and
exit 1; a clean tree exits 0.

  portability  rule 1: no GNU extensions in src/ or include/: statement
               expressions "({", typeof, __typeof__, and __attribute__
               but in the first branch of an #if that tests the
               compiler (__GNUC__, __clang__, __has_attribute) and has an
               #else, the portable fallback.
  endianness   rule 4: no load through a cast to a pointer to a type
               wider than a byte, *(uint16_t *)p or ((uint16_t *)p)[i],
               in the core or the public headers.
  global-state rule 5: no object at file scope in src/core/ that is not
               const: everything lives in gb_core_t.
  malloc       rule 6: no malloc, calloc, realloc, aligned_alloc, free,
               strdup or strndup in src/core/.
  platform     rule 7: src/core/ includes only the C library headers that
               need no platform (the freestanding ones, string.h and
               assert.h) and its own quoted headers; a library header in
               quotes is still the library's.
  language     rule 8: no C++ or Objective-C source in src/ or include/.
  hacks        anti-hack rule 8: every HACK: comment in src/ and include/
               sits in a branch built with GB_HACKS: after #ifdef GB_HACKS
               or #if defined(GB_HACKS), or the #else of #ifndef GB_HACKS.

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
# Every header of the C17 library (7.1.2), and the platforms' commonest
# (the POSIX folder sys/ is told by its name).
C_LIBRARY = CORE_HEADERS | frozenset((
    "complex.h", "ctype.h", "errno.h", "fenv.h", "inttypes.h", "locale.h",
    "math.h", "setjmp.h", "signal.h", "stdatomic.h", "stdio.h",
    "stdlib.h", "tgmath.h", "threads.h", "time.h", "uchar.h", "wchar.h",
    "wctype.h", "unistd.h", "pthread.h", "windows.h",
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
# A cast to a pointer to a type wider than a byte, then a load through it:
# *(T *)p or ((T *)p)[i]. A byte has no byte order, so uint8_t and char
# are left out.
WIDE = (r"(?:const\s+|volatile\s+)*"
        r"(?:u?int(?:16|32|64)_t|unsigned(?:\s+(?:short|int|long))*"
        r"|signed(?:\s+(?:short|int|long))*|short|long(?:\s+long)?|int)"
        r"(?:\s+(?:const|volatile))*\s*\*\s*\)")
PUN = re.compile(r"\*\s*\(\s*" + WIDE
                 + r"|\(\s*\(\s*" + WIDE + r"\s*[\w.>-]+\s*\)\s*\[")
ALLOC = re.compile(r"\b(malloc|calloc|realloc|aligned_alloc|free|strdup"
                   r"|strndup)\s*\(")
INCLUDE = re.compile(r"^\s*#\s*include\s*([<\"])([^>\"]*)[>\"]", re.M)


class Region(NamedTuple):
    """One #if ... #endif: its condition, the line of the #if, of its
    first #else or #elif (0 if none) and of its #endif."""
    cond: str
    start: int
    split: int
    end: int


def regions(code: str) -> List[Region]:
    found: List[Region] = []
    stack: List[List] = []
    for number, line in enumerate(code.split("\n"), start=1):
        m = CONDITIONAL.match(line)
        if not m:
            continue
        kind = m.group(1)
        if kind in ("if", "ifdef", "ifndef"):
            stack.append([line.strip(), number, 0])
        elif kind in ("else", "elif") and stack:
            if not stack[-1][2]:
                stack[-1][2] = number
        elif kind == "endif" and stack:
            cond, start, split = stack.pop()
            found.append(Region(cond, start, split, number))
    return found


# A test of the compiler, whose #else is the portable fallback.
COMPILER = re.compile(r"\b(__GNUC__|__clang__|__has_attribute)\b")


def check_portability(path: str, code: str) -> List[Finding]:
    found = []
    for m in GNU.finditer(code):
        found.append(Finding(path, line_of(code, m.start()), "portability",
                             f"GNU extension {m.group(0)!r} (AGENTS.md, "
                             "rule 1)"))
    spans = regions(code)
    for m in ATTRIBUTE.finditer(code):
        line = line_of(code, m.start())
        inner = [r for r in spans if r.start < line < r.end]
        # The innermost region must test the compiler, the attribute must
        # sit in its first branch, and an #else must give the fallback.
        ok = False
        if inner:
            r = max(inner, key=lambda r: r.start)
            ok = (bool(COMPILER.search(r.cond)) and r.split > line
                  and not r.cond.startswith(("#ifndef", "# ifndef")))
        if not ok:
            found.append(Finding(path, line, "portability",
                                 "__attribute__ outside an #if that tests "
                                 "the compiler and has an #else fallback "
                                 "(AGENTS.md, rule 1)"))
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


def check_platform(path: str, code: str, raw: str) -> List[Finding]:
    """Reads the names from the raw text, at the offsets of the includes
    the blanked code still has (blanking empties a quoted name)."""
    found = []
    for at in INCLUDE.finditer(code):
        m = INCLUDE.match(raw, at.start())
        if not m:
            continue
        name = m.group(2)
        # A quoted name falls back to the system's path, so a C library
        # header in quotes is the library's all the same.
        library = name in C_LIBRARY or name.startswith("sys/")
        if name in CORE_HEADERS or (m.group(1) == '"' and not library):
            continue
        found.append(Finding(path, line_of(code, m.start()), "platform",
                             f"{name} in the core, which knows nothing "
                             "of the platform (AGENTS.md, rule 7)"))
    return found


def top_level(code: str) -> List[Tuple[int, str]]:
    """The declarations at file scope that end in ';', with the offset
    each starts at: what is left once preprocessor lines and the bodies
    of functions and initialisers are skipped."""
    code = blank_directives(code)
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


def blank_directives(code: str) -> str:
    """The code with each preprocessor directive blanked, the lines a
    trailing backslash continues it onto included."""
    lines = code.split("\n")
    out, going = [], False
    for ln in lines:
        directive = going or ln.lstrip().startswith("#")
        out.append(" " * len(ln) if directive else ln)
        going = directive and ln.rstrip().endswith("\\")
    return "\n".join(out)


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


def is_const(head: str) -> bool:
    """Whether the object a declaration names is const: the qualifier
    after the last '*' (a const pointer), or anywhere when there is no
    pointer. `const char *names[]` is an array of writable pointers."""
    tail = head.rsplit("*", 1)[1] if "*" in head else head
    return bool(re.search(r"\bconst\b", tail))


STATIC = re.compile(r"static\b")
OBJECT_FREE = re.compile(r"^\s*(typedef|_Static_assert|static_assert)\b")


def check_global_state(path: str, code: str) -> List[Finding]:
    found = []
    for start, decl in top_level(code):
        text = " ".join(flatten(decl).split())
        if not text or OBJECT_FREE.match(text):
            continue
        head = text.split("=", 1)[0]
        # A function's prototype: its declarator is a name followed by its
        # parameters, with no array before them and no pointer in
        # parentheses (a pointer to a function is an object).
        call = re.search(r"\w\s*\(", head)
        if (call and "[" not in head[:call.start()]
                and not re.search(r"\(\s*\*", head)):
            continue
        if re.fullmatch(r"(struct|union|enum)(\s+\w+)?\s*(\{\})?\s*",
                        head):
            continue
        if is_const(head):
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
            if not is_const(decl.split("=", 1)[0]):
                found.append(Finding(path, line_of(code, i), "global-state",
                                     "static object in a function; state "
                                     "lives in gb_core_t (AGENTS.md, "
                                     "rule 5)"))
    return found


# The tests of the switch a region can start with: the hacks' branch is
# the first one after #ifdef GB_HACKS or #if defined(GB_HACKS) (with no
# "!" and nothing but "&&" after it), and the #else after #ifndef GB_HACKS.
IFDEF_HACKS = re.compile(r"^\s*#\s*ifdef\s+GB_HACKS\s*$")
IFNDEF_HACKS = re.compile(r"^\s*#\s*ifndef\s+GB_HACKS\s*$")
IF_HACKS = re.compile(r"^\s*#\s*(?:el)?if\s+defined\s*(?:\(\s*GB_HACKS\s*\)"
                      r"|GB_HACKS\b)\s*(?:&&[^|]*)?$")


def check_hacks(path: str, raw: str) -> List[Finding]:
    """HACK: comments only in a branch built with GB_HACKS defined, read on
    the raw text (comments included), along the #if stack. Each frame is
    [whether its current branch has the hacks, whether its #else does]."""
    found = []
    stack: List[List[bool]] = []
    for number, line in enumerate(raw.split("\n"), start=1):
        m = CONDITIONAL.match(line)
        if m:
            kind = m.group(1)
            if kind in ("if", "ifdef", "ifndef"):
                if IFDEF_HACKS.match(line) or IF_HACKS.match(line):
                    stack.append([True, False])
                elif IFNDEF_HACKS.match(line):
                    stack.append([False, True])
                else:
                    stack.append([False, False])
            elif kind == "elif" and stack:
                stack[-1] = [bool(IF_HACKS.match(line)), False]
            elif kind == "else" and stack:
                stack[-1] = [stack[-1][1], False]
            elif kind == "endif" and stack:
                stack.pop()
            continue
        if "HACK:" in line and not any(f[0] for f in stack):
            found.append(Finding(path, number, "hacks",
                                 "HACK: outside a branch built with "
                                 "GB_HACKS (AGENTS.md, anti-hack rule 8)"))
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
        found += check_platform(path, code, raw)
        found += check_global_state(path, code)
    raw_lines = raw.split("\n")
    return [f for f in found if not allowed(raw_lines, f.line, f.rule)]


# Sources of another language than C: none may sit in src/ or include/
# (AGENTS.md, rule 8).
OTHER_LANGUAGES = (".cpp", ".cc", ".cxx", ".c++", ".hpp", ".hh", ".hxx",
                   ".m", ".mm")


def tracked_files(root: str) -> List[str]:
    out = subprocess.run(["git", "ls-files", "-z", "--", "src/", PUBLIC],
                         cwd=root, check=True, capture_output=True).stdout
    return [p for p in out.decode().split("\0")
            if p.endswith((".c", ".h") + OTHER_LANGUAGES)]


def main(argv: List[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".",
                        help="the repository's root (default: .)")
    args = parser.parse_args(argv)
    found: List[Finding] = []
    for path in tracked_files(args.root):
        if path.endswith(OTHER_LANGUAGES):
            found.append(Finding(path, 1, "language", "a source that is not "
                                 "C in src/ or include/ (AGENTS.md, "
                                 "rule 8)"))
            continue
        with open(os.path.join(args.root, path), encoding="utf-8") as f:
            found += check_file(path, f.read())
    for f in found:
        print(f, file=sys.stderr)
    print(f"code rules: {len(found)} finding(s)")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
