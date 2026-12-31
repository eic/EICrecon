#!/usr/bin/env python3
"""Verify that no floating-point field in the 'events' tree contains NaN.

All floating-point leaves are checked, including nested components, fixed-size
arrays, vector members (_<Coll>_<member>) and podio user parameters. Infinities
are not reported."""
import sys
import argparse
import numpy as np
import awkward as ak
import uproot


# Fields with known NaN values, named as printed by this script. These are
# still reported (as KNOWN) but do not contribute to the non-zero exit code.
# NaNs are rare and sample dependent, so all output fields that share the
# responsible calculation are listed.
KNOWN_ISSUES = {
    # ActsToTracks: sqrt of a negative time variance
    "CentralCKFTimeTracks.timeError",
    "CentralCKFTimeTracksUnfiltered.timeError",
    "CentralCKFTruthSeededTimeTracks.timeError",
    "CentralCKFTruthSeededTimeTracksUnfiltered.timeError",
    # TransformBreitFrame: beta >= 1 when x and Q2 are zero or negative, for which
    # ROOT::Math::Boost leaves its matrix uninitialized
    "GeneratedBreitFrameParticles.energy",
    "GeneratedBreitFrameParticles.momentum.x",
    "GeneratedBreitFrameParticles.momentum.y",
    "GeneratedBreitFrameParticles.momentum.z",
    "ReconstructedBreitFrameParticles.energy",
    "ReconstructedBreitFrameParticles.momentum.x",
    "ReconstructedBreitFrameParticles.momentum.y",
    "ReconstructedBreitFrameParticles.momentum.z",
    # HadronicFinalState: acos(0/0) when sigma and pT are both zero
    "HadronicFinalState.gamma",
    # InclusiveKinematics*: sqrt of a negative W^2
    "InclusiveKinematicsDA.W",
    "InclusiveKinematicsESigma.W",
    "InclusiveKinematicsElectron.W",
    "InclusiveKinematicsJB.W",
    "InclusiveKinematicsSigma.W",
}


def float_leaves(array, name):
    """Yield (name, array) for every floating-point leaf of an awkward array.

    Works for both RNTuple-backed containers (nested records) and TTree-backed
    containers (records with dotted, fully qualified field names).
    """
    if array.fields:
        for field in array.fields:
            leaf = field if field.startswith(f"{name}.") else f"{name}.{field}"
            yield from float_leaves(array[field], leaf)
    elif np.asarray(ak.flatten(array, axis=None)).dtype.kind == "f":
        yield name, array


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("file", help="podio ROOT file")
    args = ap.parse_args()

    events = uproot.open(args.file)["events"]

    checked = 0
    errors = 0
    for key in events.keys(recursive=False):
        a = events[key].arrays()
        # Unsplit branches and top-level RNTuple fields come wrapped in a
        # record with the key as its only field.
        if a.fields == [key]:
            a = a[key]
        for name, leaf in float_leaves(a, key):
            checked += 1
            is_nan = np.isnan(leaf)
            n_nan = int(ak.sum(is_nan, axis=None))
            if n_nan == 0:
                continue
            in_event = is_nan
            while in_event.ndim > 1:
                in_event = ak.any(in_event, axis=-1)
            entries = np.flatnonzero(np.asarray(in_event))
            known = name in KNOWN_ISSUES
            errors += not known
            print(f"{'KNOWN' if known else 'ERROR'}: field {name} has {n_nan} NaN out of "
                  f"{int(ak.count(leaf, axis=None))} value(s) in {len(entries)} event(s), "
                  f"first at entry {entries[0]}")

    print(f"\nChecked {checked} floating-point fields; {errors} unexpected error(s) (known issues excluded).")
    if checked == 0:
        print("ERROR: no floating-point fields found")
        errors += 1
    sys.exit(1 if errors else 0)


if __name__ == "__main__":
    main()
