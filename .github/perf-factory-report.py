#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
"""Group `perf script` samples by JANA factory.

Reads `perf script` output (plain or gzip) and attributes each sample to
the JANA component whose Process() frame is closest to the leaf:
  - self:      time in the factory itself, excluding nested factories that it
               triggered through its inputs
  - inclusive: time in the factory and everything it triggered
Samples whose call stack does not reach any JANA component (e.g. truncated
frame-pointer stacks through libraries built without frame pointers) are
counted as unattributed.

Factories are identified by class name. Shared object names are not used,
since template instantiations (JOmniFactory<...>) may be resolved to any
plugin that contains them.
"""

import argparse
import collections
import gzip
import re
import sys

# Process() frames of JANA components, closest-to-leaf match wins
COMPONENT_PATTERNS = [
    # JOmniFactory<eicrecon::Foo_factory, eicrecon::FooConfig>::Process(...)
    # JOmniFactory<eicrecon::Bar_factory<T, false>, eicrecon::NoConfig>::Process(...)
    re.compile(r"JOmniFactory<eicrecon::(\w+_factory(?:<[^,>]*(?:,[^>]*)?>)?)\s*,.*>::Process\("),
    # eicrecon::Foo_factory::Process(...) (non-omni or Process(int, unsigned long))
    re.compile(r"eicrecon::(\w+_factory)::Process\("),
    # JEventProcessor / JEventSource implementations
    re.compile(r"\b(JEventProcessor\w+)::Process\("),
    re.compile(r"\b(JEventSource\w+)::(?:Emit|GetEvent)\("),
]


def frame_component(frame):
    for pattern in COMPONENT_PATTERNS:
        m = pattern.search(frame)
        if m:
            return m.group(1)
    return None


def samples(stream):
    """Yield the list of stack frames (leaf first) of each sample.

    Stack frames are indented with a tab. Any other nonblank line is a sample
    header, which perf pads with leading spaces (right-aligned command name)
    for events without call graphs. Those samples are also not separated by
    blank lines, so a header always ends the previous sample.
    """
    stack = None
    for line in stream:
        if not line.strip():
            if stack is not None:
                yield stack
            stack = None
        elif line[0] == "\t":
            if stack is not None:
                stack.append(line.strip())
        else:
            if stack is not None:
                yield stack
            stack = []  # sample header line
    if stack is not None:
        yield stack


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("input", help="perf script output (.gz allowed), '-' for stdin")
    parser.add_argument("--percent-limit", type=float, default=0.1)
    args = parser.parse_args()

    if args.input == "-":
        stream = sys.stdin
    elif args.input.endswith(".gz"):
        stream = gzip.open(args.input, "rt", errors="replace")
    else:
        stream = open(args.input, errors="replace")

    total = 0
    unattributed = 0
    self_counts = collections.Counter()
    incl_counts = collections.Counter()
    for stack in samples(stream):
        total += 1
        components = [c for c in map(frame_component, stack) if c is not None]
        if not components:
            unattributed += 1
            continue
        self_counts[components[0]] += 1
        for c in set(components):
            incl_counts[c] += 1

    if total == 0:
        print("No samples found", file=sys.stderr)
        return 1

    def pct(n):
        return 100.0 * n / total

    print(f"# Samples: {total}")
    print(f"# Attributed to a JANA component: {total - unattributed} ({pct(total - unattributed):.1f}%)")
    print(f"# Unattributed (stack does not reach a Process() frame): {unattributed} ({pct(unattributed):.1f}%)")
    print("# Percentages are of all samples. Self excludes nested factories.")
    print("#")
    print(f"# {'Self':>7}  {'Incl':>7}  Component")
    for name, n in sorted(self_counts.items(), key=lambda kv: (-kv[1], kv[0])):
        if pct(n) < args.percent_limit and pct(incl_counts[name]) < args.percent_limit:
            continue
        print(f"  {pct(n):6.2f}%  {pct(incl_counts[name]):6.2f}%  {name}")
    # components that only appear inclusively (all their self time is in nested factories)
    for name, n in sorted(incl_counts.items(), key=lambda kv: (-kv[1], kv[0])):
        if name in self_counts or pct(n) < args.percent_limit:
            continue
        print(f"  {0.0:6.2f}%  {pct(n):6.2f}%  {name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
