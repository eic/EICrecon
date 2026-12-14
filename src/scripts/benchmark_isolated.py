#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 EICrecon Authors
"""Isolated per-algorithm benchmark: time one factory on fixed, realistic inputs.

  input file ──► eicrecon (stage-1 build), outputs = closure(inputs of X) ──► stage1.edm4eic.root
                                                                                │
                      ┌─────────────────────────────────────────────────────────┤
                      ▼                                                         ▼
         eicrecon (build A), only X, 1 thread                    eicrecon (build B), only X, 1 thread
                      └───────────── compare X self time (janatop) ─────────────┘

1. flags:   eicrecon -Pplugins=dump_flags on 1 event, to read the wiring
2. closure: benchmark_input_closure.py (inputs of X, closed under relations)
3. stage 1: eicrecon writes the closure (first --build, unless --stage1-build)
4. verify:  verify_for_dangling_references.py on the stage-1 file
5. stage 2: per build and repeat, eicrecon -Pnthreads=1 on the stage-1 file with
            only X's outputs requested; X's self time from janatop, leaving out
            the first --skip-events events of each event slot (warm-up, lazy init)

Self time = time other components waited on X minus time X waited on its inputs
(here: reading them from the stage-1 file). Results go to <workdir>/results.json
and, as markdown, to --summary (e.g. $GITHUB_STEP_SUMMARY).

Example:
  benchmark_isolated.py --input sim.edm4hep.root --build head=install \\
      --workdir bench LFHCALIslandProtoClusters
"""

import argparse
import json
import os
import re
import shlex
import statistics
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import benchmark_input_closure as bic  # noqa: E402

UNITS_MS = {"us": 1e-3, "ms": 1.0, "s": 1e3}


def build_env(prefix):
    """Environment for an install prefix; '-' = use eicrecon from PATH unchanged."""
    env = dict(os.environ)
    if prefix == "-":
        return "eicrecon", env
    prefix = Path(prefix).resolve()
    env["LD_LIBRARY_PATH"] = f"{prefix}/lib" + (":" + env["LD_LIBRARY_PATH"] if env.get("LD_LIBRARY_PATH") else "")
    env["JANA_PLUGIN_PATH"] = f"{prefix}/lib/EICrecon/plugins" + (
        ":" + env["JANA_PLUGIN_PATH"] if env.get("JANA_PLUGIN_PATH") else ""
    )
    return str(prefix / "bin" / "eicrecon"), env


def run(cmd, env, log):
    print("+ " + shlex.join(cmd), file=sys.stderr, flush=True)
    t0 = time.monotonic()
    with open(log, "w") as f:
        p = subprocess.run(cmd, env=env, stdout=f, stderr=subprocess.STDOUT)
    dt = time.monotonic() - t0
    if p.returncode != 0:
        sys.stderr.write(Path(log).read_text(errors="replace")[-5000:])
        raise SystemExit(f"error: exit code {p.returncode}, log: {log}")
    return dt


def parse_janatop(text, collection):
    """Return (self time of the factory making `collection` in ms, events counted, warm-up left out)."""
    m = re.findall(r"janatop: statistics over (\d+) events", text)
    if m:
        events, skipped = int(m[-1]), True
    else:  # janatop without janatop:skip_events: all events, including warm-up
        m = re.findall(r"Completed events \[count\]:\s+(\d+)", text)
        if not m:
            raise SystemExit("error: cannot find the number of events in the eicrecon log")
        events, skipped = int(m[-1]), False
    lines = text.splitlines()
    starts = [i for i, line in enumerate(lines) if line.rstrip().endswith("Factories:")]
    if not starts:
        raise SystemExit("error: no janatop 'Factories:' table in the eicrecon log")
    pattern = re.compile(r"(-?[\d.]+) (us|ms|s) \(\s*-?[\d.]+%\) (\S+)\s*$")
    for line in lines[starts[-1] + 1 :]:
        m = pattern.search(line)
        if not m:
            break
        node = m.group(3)
        if node == collection or node.endswith(":" + collection):
            return float(m.group(1)) * UNITS_MS[m.group(2)], events, skipped
    raise SystemExit(f"error: factory for '{collection}' not in the janatop 'Factories:' table")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("outputs", nargs="+", help="output collection(s) of the factory under test")
    ap.add_argument("--input", required=True, help="input file for stage 1 (e.g. simulation)")
    ap.add_argument(
        "--build",
        action="append",
        required=True,
        metavar="LABEL=PREFIX",
        help="install prefix to benchmark, repeatable; PREFIX '-' = eicrecon from PATH",
    )
    ap.add_argument("--stage1-build", help="LABEL of the build that writes stage 1 (default: first --build)")
    ap.add_argument("--workdir", default="benchmark", help="output directory (default: %(default)s)")
    ap.add_argument("--nevents", type=int, help="events for stage 1 (default: all)")
    ap.add_argument("--skip-events", type=int, default=2, help="janatop:skip_events (default: %(default)s)")
    ap.add_argument("--repeat", type=int, default=3, help="stage-2 runs per build (default: %(default)s)")
    ap.add_argument("--jana-options", default="", help="extra eicrecon arguments, e.g. \"$JANA_OPTIONS\"")
    ap.add_argument("--summary", help="append a markdown summary to this file")
    args = ap.parse_args()

    builds = {}
    for b in args.build:
        label, _, prefix = b.partition("=")
        if not prefix:
            raise SystemExit(f"error: --build expects LABEL=PREFIX, got '{b}'")
        builds[label] = build_env(prefix)
    stage1 = args.stage1_build or next(iter(builds))
    if stage1 not in builds:
        raise SystemExit(f"error: --stage1-build {stage1} is not a --build label")

    wd = Path(args.workdir)
    wd.mkdir(parents=True, exist_ok=True)
    opts = shlex.split(args.jana_options)
    exe, env = builds[stage1]
    collection = args.outputs[0]

    # 1. wiring
    flags = wd / "flags.json"
    run(
        [exe, *opts, "-Pjana:nevents=1", "-Pplugins=dump_flags", f"-Pdump_flags:json={flags}",
         "-Ppodio:output_collections=EventHeader", f"-Ppodio:output_file={wd / 'flags.edm4eic.root'}", args.input],
        env, wd / "flags.log",
    )

    # 2. closure
    wiring = bic.load_wiring(flags)
    factory, seeds, closure, unresolved = bic.closure(
        wiring, args.outputs, bic.FileRelations(args.input), ["EventHeader"]
    )
    if unresolved:
        print(f"warning: relations not followed for: {','.join(unresolved)}", file=sys.stderr)
    (wd / "closure.txt").write_text(",".join(closure) + "\n")

    # 3. stage 1
    stage1_file = wd / "stage1.edm4eic.root"
    nev = [f"-Pjana:nevents={args.nevents}"] if args.nevents else []
    run(
        [exe, *opts, *nev, f"-Ppodio:output_collections={','.join(closure)}",
         f"-Ppodio:output_file={stage1_file}", args.input],
        env, wd / "stage1.log",
    )

    # 4. verify
    verify = Path(__file__).resolve().parent / "verify_for_dangling_references.py"
    run([sys.executable, str(verify), str(stage1_file)], dict(os.environ), wd / "verify.log")

    # 5. stage 2, alternating builds
    results = {label: [] for label in builds}
    labels = list(builds)
    for r in range(args.repeat):
        for label in labels[r % len(labels) :] + labels[: r % len(labels)]:
            exe, env = builds[label]
            log = wd / f"stage2_{label}_{r}.log"
            wall = run(
                # parameter_strictness=1: builds without janatop:skip_events warn instead of failing
                [exe, *opts, "-Pnthreads=1", "-Pplugins=janatop", f"-Pjanatop:skip_events={args.skip_events}",
                 "-Pjana:parameter_strictness=1",
                 f"-Ppodio:output_collections={','.join(args.outputs)}",
                 f"-Ppodio:output_file={wd / f'stage2_{label}_{r}.edm4eic.root'}", str(stage1_file)],
                env, log,
            )
            total_ms, events, skipped = parse_janatop(log.read_text(errors="replace"), collection)
            results[label].append(
                {"ms_per_event": total_ms / events, "events": events, "warmup_left_out": skipped, "wall_s": wall}
            )

    out = {
        "outputs": args.outputs, "factory": factory, "inputs": seeds, "closure": closure,
        "input": str(args.input), "stage1_build": stage1, "stage1_bytes": stage1_file.stat().st_size,
        "skip_events": args.skip_events, "results": results,
    }
    (wd / "results.json").write_text(json.dumps(out, indent=2) + "\n")

    md = [
        f"### Isolated benchmark: `{collection}`",
        "",
        f"- factory `{factory}`, inputs `{','.join(seeds)}`",
        f"- input `{Path(args.input).name}`; stage 1 written by `{stage1}`: {len(closure)} collections, "
        f"{stage1_file.stat().st_size / 1e6:.1f} MB",
        f"- stage 2: 1 thread, janatop self time per event, first {args.skip_events} event(s) per event slot "
        f"left out, {args.repeat} run(s) per build",
        "",
        "| build | median ms/event | min | max | events | vs first build |",
        "|---|---|---|---|---|---|",
    ]
    ref = None
    for i, (label, runs) in enumerate(results.items()):
        v = [x["ms_per_event"] for x in runs]
        med = statistics.median(v)
        if i == 0:
            ref, rel = med, ""
        else:
            rel = f"{100 * (med / ref - 1):+.1f}%" if ref > 0 else ""
        warm = "" if all(x["warmup_left_out"] for x in runs) else " (warm-up included)"
        md.append(
            f"| `{label}` | {med:.3f} | {min(v):.3f} | {max(v):.3f} | {runs[0]['events']}{warm} | {rel} |"
        )
    text = "\n".join(md) + "\n"
    print(text)
    if args.summary:
        with open(args.summary, "a") as f:
            f.write(text + "\n")


if __name__ == "__main__":
    main()
