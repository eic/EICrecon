#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Wouter Deconinck
"""Compare podio collections between two EICrecon output files, branch by branch.

    compare_collections.py ref.edm4eic.root test.edm4eic.root B0ECalClusters [...]
    compare_collections.py ref.edm4eic.root test.edm4eic.root --prefix B0ECal
    compare_collections.py ref.edm4eic.root test.edm4eic.root --all

For each collection, all data branches ('<coll>/<coll>.<member>') and relation/vector-member
branches ('_<coll>_<rel>/...') are compared bitwise (NaN equals NaN). Relation branches
hold (collectionID, index) pairs. Collection IDs are hashes of the collection names, so they
match whenever the referenced collections have the same names.
"""

import argparse
import sys

import awkward as ak
import numpy as np
import uproot


def branches_for(tree, coll):
    names = []
    for key in tree.keys(recursive=True):
        top = key.split("/")[0]
        if top == coll or top.startswith(f"_{coll}_"):
            if "/" in key:  # leaves only
                names.append(key)
    return sorted(names)


def same(a, b):
    """Bitwise equality, so that NaN equals NaN (same payload) and -0.0 differs from 0.0"""
    if len(a) != len(b):
        return False
    if a.ndim > 1 or isinstance(a.layout, ak.contents.ListOffsetArray):
        if not ak.all(ak.num(a, axis=1) == ak.num(b, axis=1)):
            return False
        a, b = ak.flatten(a, axis=None), ak.flatten(b, axis=None)
    x, y = ak.to_numpy(a), ak.to_numpy(b)
    if x.dtype != y.dtype:
        return False
    if x.dtype.kind == "f":
        x, y = x.view(f"u{x.dtype.itemsize}"), y.view(f"u{y.dtype.itemsize}")
    return bool(np.array_equal(x, y))


def event_order(tree):
    """Entry order sorted by (run number, event number). With nthreads > 1, events are written
    in completion order, so files are compared event by event, not entry by entry."""
    keys = [f"EventHeader/EventHeader.{m}" for m in ("runNumber", "eventNumber")]
    if not all(k in tree.keys(recursive=True) for k in keys):
        return None
    runs, events = (ak.flatten(tree[k].array()).to_list() for k in keys)
    return sorted(range(len(events)), key=lambda i: (runs[i], events[i]))


def main():
    p = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    p.add_argument("ref")
    p.add_argument("test")
    p.add_argument("collections", nargs="*")
    p.add_argument("--prefix", help="compare all collections starting with this prefix")
    p.add_argument(
        "--all",
        action="store_true",
        help="compare all collections in either file (a collection missing from "
        "one file is a failure)",
    )
    args = p.parse_args()

    ref = uproot.open(args.ref)["events"]
    test = uproot.open(args.test)["events"]
    colls = list(args.collections)
    if args.prefix:
        tops = {k.split("/")[0] for k in ref.keys(recursive=False)}
        colls += sorted(t for t in tops if t.startswith(args.prefix))
    if args.all:

        def tops(tree):
            return {
                k.split("/")[0]
                for k in tree.keys(recursive=False)
                if not k.startswith("_") and not k.startswith("GP")
            }

        only = tops(ref) ^ tops(test)
        for name in sorted(only):
            print(f"ONLY IN {'ref ' if name in tops(ref) else 'test'}: {name}")
        colls += sorted(tops(ref) & tops(test))
        if only:
            print(f"{len(only)} collections present in only one file")
            return 1
    if ref.num_entries != test.num_entries:
        print(f"event count differs: {ref.num_entries} vs {test.num_entries}")
        return 1

    ref_order, test_order = event_order(ref), event_order(test)
    if (ref_order is None) != (test_order is None):
        print("EventHeader present in only one file; comparing entry by entry")
        ref_order = test_order = None

    def read(tree, order, branch):
        arr = tree[branch].array()
        return arr if order is None else arr[order]

    failures = 0
    for coll in colls:
        rb, tb = branches_for(ref, coll), branches_for(test, coll)
        if not rb:
            print(f"MISSING in ref : {coll}")
            failures += 1
            continue
        if rb != tb:
            print(f"BRANCHES differ: {coll}: {sorted(set(rb) ^ set(tb))}")
            failures += 1
            continue
        bad = [b for b in rb if not same(read(ref, ref_order, b), read(test, test_order, b))]
        n = int(ak.sum(ak.num(ref[rb[0]].array(), axis=1))) if rb else 0
        status = "IDENTICAL" if not bad else "DIFFERENT"
        print(
            f"{status:9s} {coll:45s} {len(rb):3d} branches, {n:6d} entries"
            + (f"  differing: {bad}" if bad else "")
        )
        failures += bool(bad)
    print(f"{len(colls) - failures}/{len(colls)} collections identical")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
