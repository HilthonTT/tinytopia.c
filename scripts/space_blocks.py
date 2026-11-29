#!/usr/bin/env python3
"""Insert blank lines between logical blocks inside C function bodies.

Run after clang-format (it relies on its 4-space indentation):
  * after a closing `}` when another statement follows at the same depth
  * before an `if`/`for`/`while`/`switch`/`do` block that follows a plain
    statement at the same depth
  * before a comment line that follows a statement at the same depth
Idempotent: running it twice changes nothing.
"""
import re
import sys

CONTROL = re.compile(r"^(if|for|while|switch|do)\b")
NO_GAP_AFTER_BRACE = re.compile(r"^(}|else\b|case\b|default\s*:|break;|#|//|/\*|\*)")


def indent(line):
    return len(line) - len(line.lstrip(" "))


def process(lines):
    out = []
    in_comment = False
    for i, line in enumerate(lines):
        stripped = line.strip()
        prev = out[-1] if out else ""
        pstrip = prev.strip()
        if (not in_comment and stripped and pstrip and indent(line) > 0
                and indent(prev) == indent(line) and not prev.rstrip().endswith("\\")):
            gap = False
            # after a closing brace
            if pstrip == "}" and not NO_GAP_AFTER_BRACE.match(stripped):
                gap = True
            # before a control block that follows a simple statement
            elif (CONTROL.match(stripped) and pstrip.endswith(";")
                  and not pstrip.startswith(("case ", "default"))):
                gap = True
            # before a comment that introduces the next section
            elif stripped.startswith(("/*", "//")) and pstrip.endswith(";"):
                gap = True
            if gap:
                out.append("")
        if "/*" in line and "*/" not in line.split("/*", 1)[1]:
            in_comment = True
        if in_comment and "*/" in line:
            in_comment = "/*" in line.rsplit("*/", 1)[1]
        out.append(line)
    return out


for path in sys.argv[1:]:
    with open(path) as f:
        src = f.read().split("\n")
    res = process(src)
    if res != src:
        with open(path, "w") as f:
            f.write("\n".join(res))
