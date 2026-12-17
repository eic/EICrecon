#!/usr/bin/env python3
"""Report changed files that no rule in .github/labeler.yml matches.

Usage: labeler-coverage.py <labeler.yml> <file with one changed path per line>

Only `any-glob-to-any-file` rules are used (the only kind in labeler.yml). Globs follow the
minimatch subset used there: `**` matches across directories, `*` and `?` within one.
Prints a GitHub warning (or error, with --fail) per unmatched file; exits 1 with --fail if any.
"""

import argparse
import re
import sys


def glob_to_regex(glob):
    out, i = "", 0
    while i < len(glob):
        if glob.startswith("**/", i):
            out += "(?:.*/)?"
            i += 3
        elif glob.startswith("**", i):
            out += ".*"
            i += 2
        elif glob[i] == "*":
            out += "[^/]*"
            i += 1
        elif glob[i] == "?":
            out += "[^/]"
            i += 1
        else:
            out += re.escape(glob[i])
            i += 1
    return re.compile(out + r"\Z")


def read_globs(path):
    # Globs are the quoted list items under `any-glob-to-any-file:`; avoids a YAML dependency.
    globs, in_list = [], False
    for line in open(path):
        stripped = line.strip()
        if stripped.startswith("- any-glob-to-any-file:"):
            in_list = True
            continue
        m = re.fullmatch(r'- "([^"]+)"', stripped)
        if in_list and m:
            globs.append(m.group(1))
        elif stripped:
            in_list = False
    return globs


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("labeler_yml")
    parser.add_argument("changed_files")
    parser.add_argument("--fail", action="store_true", help="fail if any file is unmatched")
    args = parser.parse_args()

    patterns = [glob_to_regex(g) for g in read_globs(args.labeler_yml)]
    if not patterns:
        print(f"::error::no globs found in {args.labeler_yml}")
        return 1
    files = [line.rstrip("\n") for line in open(args.changed_files) if line.strip()]
    unmatched = [f for f in files if not any(p.match(f) for p in patterns)]

    level = "error" if args.fail else "warning"
    for f in unmatched:
        print(f"::{level} file={f}::{f} is not matched by any rule in {args.labeler_yml}")
    print(f"{len(unmatched)} of {len(files)} changed files are not matched by any labeler rule")
    return 1 if (args.fail and unmatched) else 0


if __name__ == "__main__":
    sys.exit(main())
