#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 EICrecon Authors
"""Input collections of a factory, closed under PODIO relations.

Used by the isolated per-algorithm benchmarks (benchmark_isolated.py): stage 1
writes the collections printed here, stage 2 runs only the factory under test
on that file. The list must be closed under relations, otherwise stage 2
reads dangling references.

Wiring source: every JOmniFactory registers the parameters
  <prefix>:InputTags  and  <prefix>:OutputTags
which the dump_flags plugin writes to JSON (-Pdump_flags:json=flags.json).

Closure (a superset of the exact relation closure):
  - the inputs of the factory under test (the seeds),
  - for each collection made by a factory: that factory's inputs and its other
    outputs (relations of a factory's outputs can only point into objects it
    received, or into its own outputs),
  - for each collection not made by a factory (i.e. read from the input
    file): the targets of its relations, read from the input file
    (requires uproot; skipped with a warning without --input-file).

Check the stage-1 file with verify_for_dangling_references.py.

Example:
  benchmark_input_closure.py --flags flags.json --input-file sim.edm4hep.root \\
      LFHCALIslandProtoClusters
"""

import argparse
import json
import re
import sys
from collections import deque


def load_wiring(flags_file):
    """Return {prefix: (inputs, outputs)} from a dump_flags JSON file."""
    with open(flags_file) as f:
        entries = json.load(f)
    # entries: [name, value, default, description]
    values = {e[0]: e[1] for e in entries}
    wiring = {}
    for key, value in values.items():
        if not key.endswith(":OutputTags"):
            continue
        prefix = key[: -len(":OutputTags")]
        inputs = values.get(prefix + ":InputTags", "")
        wiring[prefix] = (split_tags(inputs), split_tags(value))
    return wiring


def split_tags(value):
    return [t.strip() for t in value.split(",") if t.strip()]


def producers_by_output(wiring):
    producers = {}
    for prefix, (_, outputs) in wiring.items():
        for out in outputs:
            producers.setdefault(out, []).append(prefix)
    return producers


def find_factory(wiring, collections):
    """Return the prefix of the single factory that makes all `collections`."""
    producers = producers_by_output(wiring)
    prefixes = set()
    for c in collections:
        if c not in producers:
            raise SystemExit(f"error: no JOmniFactory has '{c}' among its OutputTags")
        prefixes.update(producers[c])
    if len(prefixes) != 1:
        raise SystemExit(f"error: {collections} are made by {sorted(prefixes)}, expected one factory")
    return prefixes.pop()


class FileRelations:
    """Relation targets of the collections stored in a PODIO file (via uproot)."""

    _pattern = re.compile(r"^(_[^/]+_[^/.]+)(?:/\1)?\.collectionID$")

    def __init__(self, path):
        import uproot  # noqa: PLC0415 (optional dependency)

        f = uproot.open(path)
        self.events = f["events"]
        self.names_by_id = self._read_collection_table(f["podio_metadata"])
        self.collections = set(self.names_by_id.values())
        groups = sorted({m.group(1) for k in self.events.keys() for m in [self._pattern.match(k)] if m})
        # relation group '_<collection>_<relation>' -> collection (longest matching name)
        self.groups_by_collection = {}
        for g in groups:
            owners = [c for c in self.collections if g.startswith(f"_{c}_")]
            if owners:
                self.groups_by_collection.setdefault(max(owners, key=len), []).append(g)

    @staticmethod
    def _subfields(obj, group):
        """{subfield: awkward array} of a record branch (RNTuple or TTree)."""
        a = obj[group].arrays()
        if group in a.fields:  # RNTuple: nested record
            rec = a[group]
            return {name: rec[name] for name in rec.fields}
        prefix = group + "."  # TTree: dotted flat fields
        return {k[len(prefix) :]: a[k] for k in a.fields if k.startswith(prefix)}

    def _read_collection_table(self, meta):
        import awkward as ak  # noqa: PLC0415

        fields = self._subfields(meta, "events___CollectionTypeInfo")
        ids = [int(x) for x in ak.flatten(fields["collectionID"], axis=None)]
        name_field = fields.get("name")
        if name_field is None:
            raise SystemExit(
                "error: events___CollectionTypeInfo has no 'name' field; "
                f"fields are {sorted(fields)}"
            )
        names = [str(x) for x in ak.flatten(name_field, axis=None)]
        return dict(zip(ids, names))

    def targets(self, collection):
        """Names of the collections that `collection`'s relations point into."""
        import awkward as ak  # noqa: PLC0415
        import numpy as np  # noqa: PLC0415

        result = set()
        for g in self.groups_by_collection.get(collection, []):
            ids = np.unique(np.asarray(ak.flatten(self._subfields(self.events, g)["collectionID"], axis=None)))
            for i in ids:
                i = int(i)
                if i in (0, 0xFFFFFFFF):
                    continue
                if i not in self.names_by_id:
                    print(f"warning: {g} points to unknown collectionID {i:#010x}", file=sys.stderr)
                    continue
                result.add(self.names_by_id[i])
        return result


def closure(wiring, outputs, file_relations=None, always=()):
    """Collections stage 1 must write so that `outputs` can be remade in stage 2."""
    target = find_factory(wiring, outputs)
    target_outputs = set(wiring[target][1])
    producers = producers_by_output(wiring)

    seeds = list(wiring[target][0])
    result = set()
    queue = deque(seeds + [c for c in always if file_relations is None or c in file_relations.collections])
    unresolved = set()
    while queue:
        c = queue.popleft()
        if c in result:
            continue
        if c in target_outputs:
            raise SystemExit(f"error: closure reaches an output of {target}: {c}")
        result.add(c)
        if c in producers:
            for prefix in producers[c]:
                inputs, outs = wiring[prefix]
                queue.extend(inputs)
                queue.extend(outs)
        elif file_relations is not None and c in file_relations.collections:
            queue.extend(file_relations.targets(c))
        else:
            unresolved.add(c)
    return target, seeds, sorted(result), sorted(unresolved)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("outputs", nargs="+", help="output collection(s) of the factory under test")
    ap.add_argument("--flags", required=True, help="dump_flags JSON file (-Pdump_flags:json=...)")
    ap.add_argument("--input-file", help="PODIO file read by stage 1 (e.g. the simulation file)")
    ap.add_argument(
        "--always", default="EventHeader", help="comma-separated collections to add if present (default: %(default)s)"
    )
    ap.add_argument("--verbose", action="store_true", help="print the factory, seeds and closure to stderr")
    args = ap.parse_args()

    wiring = load_wiring(args.flags)
    rel = FileRelations(args.input_file) if args.input_file else None
    target, seeds, result, unresolved = closure(wiring, args.outputs, rel, split_tags(args.always))
    if args.verbose:
        print(f"factory: {target}", file=sys.stderr)
        print(f"seeds:   {','.join(seeds)}", file=sys.stderr)
        print(f"closure: {len(result)} collections", file=sys.stderr)
    if unresolved:
        print(
            f"warning: not made by a JOmniFactory and not found in the input file, relations not followed: "
            f"{','.join(unresolved)}",
            file=sys.stderr,
        )
    print(",".join(result))


if __name__ == "__main__":
    main()
