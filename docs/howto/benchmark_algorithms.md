# Benchmark a single algorithm

Full-job wall time varies by 10–30% between CI runners, and one algorithm's
cost is hidden behind all the others. The isolated benchmark times one factory
on fixed, realistic inputs instead (see [#3493](https://github.com/eic/EICrecon/issues/3493)).

```
input file ──► eicrecon (stage-1 build), outputs = closure(inputs of X) ──► stage1.edm4eic.root
                                                                              │
                     ┌────────────────────────────────────────────────────────┤
                     ▼                                                        ▼
        eicrecon (build A), only X, 1 thread                   eicrecon (build B), only X, 1 thread
                     └──────────── compare X self time (janatop) ─────────────┘
```

1. **Wiring.** Every `JOmniFactory` registers `<prefix>:InputTags` and
   `<prefix>:OutputTags`; a 1-event run with `-Pplugins=dump_flags` writes them to JSON.
2. **Input closure** (`src/scripts/benchmark_input_closure.py`). The inputs of
   factory X, closed under PODIO relations, so that the stage-1 file has no
   dangling references:
   - for a collection made by a factory: that factory's inputs and other outputs;
   - for a collection read from the input file: the targets of its relations, read
     from the file with `uproot`.

   This is a superset of the exact relation closure. Extra collections cost only I/O
   in stage 2, which is not part of X's self time.
3. **Stage 1.** `eicrecon` writes the closure with `podio:output_collections`.
   `verify_for_dangling_references.py` checks the file.
4. **Stage 2.** For each build, `eicrecon -Pnthreads=1` reads the stage-1 file
   with only X's outputs requested. X's self time comes from `janatop`
   (time waited on X minus time X waited on its inputs). The first
   `--skip-events` events of each event slot are left out (`janatop:skip_events`),
   which removes lazy initialisation. Builds alternate across `--repeat` runs.

## Run it

```bash
export DETECTOR_CONFIG=epic_craterlake_18x275
src/scripts/benchmark_isolated.py \
  --input sim_dis_18x275_minQ2=100_craterlake_18x275.edm4hep.root \
  --build base=/path/to/base/install --build head=install \
  --workdir bench --repeat 3 --skip-events 2 \
  LFHCALIslandProtoClusters
```

- `--build LABEL=PREFIX` is repeatable; `PREFIX` `-` uses `eicrecon` from `PATH`.
  The first build writes stage 1 (change with `--stage1-build`) and is the
  reference for the relative difference.
- Positional arguments are the output collections of the factory under test
  (all made by the same factory).
- Results: a markdown table on stdout (and appended to `--summary`), and
  `<workdir>/results.json`. Logs of every step are in `<workdir>`.

Only the closure:

```bash
eicrecon -Pjana:nevents=1 -Pplugins=dump_flags -Pdump_flags:json=flags.json sim.edm4hep.root
src/scripts/benchmark_input_closure.py --flags flags.json --input-file sim.edm4hep.root --verbose \
  LFHCALIslandProtoClusters
```

## In CI

The `eicrecon-benchmark-isolated` job of `linux-eic-shell.yml` runs the
benchmarks in its matrix (`collections` and the DIS sample) on the sanitizer-free
Release build (`install-clang++-eic-shell-Release-<platform>-<release>`, added in
[#3224](https://github.com/eic/EICrecon/pull/3224)). When the same artifact of the base branch is
available, it is benchmarked as `base` in the same job and writes the stage-1 file.
The table is posted as the job summary; logs and `results.json` are uploaded.
The job is `continue-on-error`: it reports numbers, it does not gate.

To add an algorithm, add a matrix entry with its output collection(s) and a
DIS sample.

## Limits

- Inputs that cannot be written to a PODIO file (e.g. Acts track containers)
  cannot be benchmarked this way.
- One thread, one operating point: no lock contention, no scaling with
  occupancy (use several samples, or a synthetic size scan).
- Factories that are not `JOmniFactory` do not appear in the wiring; collections
  they make are reported as unresolved and their relations are not followed.
- Only the factory that makes the requested collections is timed; if that
  factory itself requests other factories' outputs, those run too but are timed
  separately.
