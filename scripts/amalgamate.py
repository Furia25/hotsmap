#!/usr/bin/env python3
"""Merge the hotsmap headers into one self-contained header.

    python3 scripts/amalgamate.py                 # writes single_include/hotsmap.hpp
    python3 scripts/amalgamate.py --check         # exit 1 if the committed file is stale
    python3 scripts/amalgamate.py -o my/hotsmap.hpp

How it works
  * Starts from include/hotsmap/hotsmap.hpp and follows every project-local
    #include ("x.hpp" or <hotsmap/x.hpp>) depth-first, pasting each file once,
    at the place of its first #include (so dependency order is preserved).
  * Each header's include guard is stripped while it is analysed, then put back
    around the pasted text with the same macro name, so the single header and
    the multi-header tree can be included in the same translation unit.
    One extra guard wraps the whole output.
  * System includes (<...>) found at the top level of a file are collected,
    de-duplicated, sorted and emitted once at the top. System includes that
    sit inside #if blocks (e.g. <initializer_list> under HOTSMAP_CXX11) stay
    where they are.
  * The output is deterministic (no timestamp), hence --check in CI.

Rules the headers must follow (the script fails loudly otherwise):
  * every header is wrapped in a classic #ifndef/#define ... #endif guard;
  * project-local includes appear outside of any #if block.
"""

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
INCLUDE_DIR = ROOT / "include"
ENTRY = "hotsmap/hotsmap.hpp"
OUTPUT = ROOT / "single_include" / "hotsmap.hpp"

RE_INCLUDE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]')
RE_COND_OPEN = re.compile(r'^\s*#\s*(if|ifdef|ifndef)\b')
RE_COND_CLOSE = re.compile(r'^\s*#\s*endif\b')
RE_IFNDEF = re.compile(r'^\s*#\s*ifndef\s+(\w+)\s*$')
RE_DEFINE = re.compile(r'^\s*#\s*define\s+(\w+)\s*$')
RE_VERSION = re.compile(r'#\s*define\s+HOTSMAP_VERSION_STRING\s+"([^"]+)"')


class AmalgamationError(Exception):
    pass


def is_directive(line):
    return line.lstrip().startswith("#")


def strip_guard(path, lines):
    """Remove the #ifndef X / #define X ... #endif wrapper of a header."""
    directives = [i for i, l in enumerate(lines) if is_directive(l)]
    if len(directives) < 3:
        raise AmalgamationError("%s: no include guard found" % path)
    first, second, last = directives[0], directives[1], directives[-1]
    m = RE_IFNDEF.match(lines[first])
    d = RE_DEFINE.match(lines[second])
    if not m or not d or m.group(1) != d.group(1):
        raise AmalgamationError(
            "%s: expected '#ifndef X' followed by '#define X' as first directives" % path)
    if not RE_COND_CLOSE.match(lines[last]):
        raise AmalgamationError("%s: last directive must be the guard's #endif" % path)
    if any(l.strip() for l in lines[last + 1:] if not l.strip().startswith(("//", "/*", "*"))):
        raise AmalgamationError("%s: code found after the guard's #endif" % path)
    return m.group(1), lines[:first] + lines[second + 1:last] + lines[last + 1:]


def resolve_local(current, kind, name):
    """Return the Path of a project-local include, or None for system headers."""
    candidates = []
    if kind == '"':
        candidates.append((current.parent / name).resolve())
    candidates.append((INCLUDE_DIR / name).resolve())
    for c in candidates:
        if c.is_file() and INCLUDE_DIR in c.parents:
            return c
    return None


class Amalgamator:
    def __init__(self):
        self.done = set()
        self.system_includes = set()

    def process(self, path):
        rel = path.relative_to(INCLUDE_DIR).as_posix()
        lines = path.read_text(encoding="utf-8").splitlines()
        guard, lines = strip_guard(rel, lines)

        # Each pasted file keeps its ORIGINAL guard macro. That makes the single
        # header and the multi-header tree interchangeable: if both end up in the
        # same translation unit, whichever comes second is skipped.
        out = ["/* ---- begin %s ---- */" % rel, "#ifndef %s" % guard, "# define %s" % guard]
        depth = 0
        for line in lines:
            m = RE_INCLUDE.match(line)
            if m:
                kind, name = m.groups()
                local = resolve_local(path, kind, name)
                if local is not None:
                    if depth != 0:
                        raise AmalgamationError(
                            "%s: local include of %s inside an #if block" % (rel, name))
                    if local not in self.done:
                        self.done.add(local)
                        out.extend(self.process(local))
                    continue
                if depth == 0 and kind == "<":
                    self.system_includes.add(name)
                    continue
            if RE_COND_OPEN.match(line):
                depth += 1
            elif RE_COND_CLOSE.match(line):
                depth -= 1
            out.append(line)
        if depth != 0:
            raise AmalgamationError("%s: unbalanced #if/#endif" % rel)
        out.append("#endif /* %s */" % guard)
        out.append("/* ---- end %s ---- */" % rel)
        out.append("")
        return out

    def run(self, entry):
        entry_path = (INCLUDE_DIR / entry).resolve()
        self.done.add(entry_path)
        body = self.process(entry_path)
        return body


def read_version():
    text = (INCLUDE_DIR / "hotsmap" / "config.hpp").read_text(encoding="utf-8")
    m = RE_VERSION.search(text)
    if not m:
        raise AmalgamationError("HOTSMAP_VERSION_STRING not found in config.hpp")
    return m.group(1)


def generate():
    amalgam = Amalgamator()
    body = amalgam.run(ENTRY)
    version = read_version()

    header = [
        "/*",
        " * hotsmap %s - single-header edition" % version,
        " *",
        " * Open-addressing hash map for C++98 (works up to C++20).",
        " * https://github.com/Furia25/hotsmap",
        " *",
        " * THIS FILE IS GENERATED by scripts/amalgamate.py - DO NOT EDIT.",
        " * Edit the headers under include/hotsmap/ and regenerate.",
        " *",
        " * Usage: copy this file next to your sources, then",
        " *     #include \"hotsmap.hpp\"",
        " *     hotsmap::HashMap<std::string, int> map;",
        " *",
        " * Released under the MIT License (see LICENSE).",
        " */",
        "",
        "#ifndef HOTSMAP_SINGLE_HEADER_HPP",
        "# define HOTSMAP_SINGLE_HEADER_HPP",
        "",
    ]
    for name in sorted(amalgam.system_includes):
        header.append("# include <%s>" % name)
    header.append("")
    footer = ["#endif /* HOTSMAP_SINGLE_HEADER_HPP */", ""]
    return "\n".join(header + body + footer)


def main():
    parser = argparse.ArgumentParser(description="Generate the hotsmap single header.")
    parser.add_argument("-o", "--output", type=Path, default=OUTPUT,
                        help="output file (default: single_include/hotsmap.hpp)")
    parser.add_argument("--check", action="store_true",
                        help="do not write; exit 1 if the output file is out of date")
    args = parser.parse_args()

    try:
        text = generate()
    except AmalgamationError as err:
        print("amalgamate: error: %s" % err, file=sys.stderr)
        return 2

    if args.check:
        current = args.output.read_text(encoding="utf-8") if args.output.exists() else None
        if current != text:
            print("amalgamate: %s is out of date, run: python3 scripts/amalgamate.py"
                  % args.output, file=sys.stderr)
            return 1
        print("amalgamate: %s is up to date" % args.output)
        return 0

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(text, encoding="utf-8")
    print("amalgamate: wrote %s (%d lines)" % (args.output, text.count("\n")))
    return 0


if __name__ == "__main__":
    sys.exit(main())
