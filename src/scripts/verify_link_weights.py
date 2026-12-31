#!/usr/bin/env python3
"""Verify the weights of association and link collections in the 'events' tree.

Normalization: for collections that relate reconstructed objects to simulated
objects, weights must be non-negative and sum to 1 for each reconstructed object
that has at least one relation. Reconstructed objects without any relation (e.g.
noise hits) are allowed. Subset collections are not checked, since they may
contain only some of the relations of an object.

Identity: <X>Links must contain the same (from, to, weight) entries as
<X>Associations (or <X>Matches), irrespective of their order. This is checked
only when both collections are in the file, and includes subset collections."""
import sys
import re
import argparse
from collections import Counter
from functools import cache
import numpy as np
import awkward as ak
import uproot


# Collections with known unnormalized weights. These are still reported (as
# KNOWN) but do not contribute to the non-zero exit code. Only the name of the
# links is listed, which also covers the corresponding associations. All output
# collections that share the responsible calculation are listed.
KNOWN_NORMALIZATION_ISSUES = {
    # SiliconTrackerDigi, MPGDTrackerDigi: weight 1 for each of multiple sim hits
    "B0TrackerRawHitLinks",
    "BackwardMPGDEndcapRawHitLinks",
    "ForwardMPGDEndcapRawHitLinks",
    "ForwardOffMTrackerRawHitLinks",
    "ForwardRomanPotRawHitLinks",
    "MPGDBarrelRawHitLinks",
    "OuterMPGDBarrelRawHitLinks",
    "SiBarrelRawHitLinks",
    "SiBarrelVertexRawHitLinks",
    "SiEndcapTrackerRawHitLinks",
    "TOFBarrelSharedRawHitLinks",
    "TOFEndcapSharedRawHitLinks",
    "TaggerTrackerRawHitLinks",
    # CalorimeterHitDigi: normalized to the energy sum after resolution smearing
    "EcalBarrelImagingRawHitLinks",
    # CalorimeterClusterRecoCoG: contributions in GeV, normalized to sim hit
    # energies that EdepToNpeConversion has converted to photoelectrons
    "EcalBarrelScFiClusterLinks",
    "EcalBarrelScFiTopoClusterLinks",
    # ActsToTracks: normalized to all hits, including those without associations
    # (noise hits, and EcalBarrelImagingTrackerRecHits, which have no raw hit)
    "CentralCKFTimeTrackLinks",
    "CentralCKFTimeTrackUnfilteredLinks",
    "CentralCKFTrackLinks",
    "CentralCKFTrackUnfilteredLinks",
    "CentralCKFTruthSeededTimeTrackLinks",
    "CentralCKFTruthSeededTimeTrackUnfilteredLinks",
    "CentralCKFTruthSeededTrackLinks",
    "CentralCKFTruthSeededTrackUnfilteredLinks",
    # Propagated from the tracks above
    "ReconstructedChargedParticleLinks",
    "ReconstructedParticleLinks",
    "ReconstructedParticleZeroLinks",
    "ReconstructedTruthSeededChargedParticleLinks",
}

# Absolute tolerance on the sum of the (single precision) weights
TOLERANCE = 1e-4

# Names of the (reconstructed, simulated) or (from, to) relations
RELATIONS = [("from", "to"), ("rec", "sim"), ("rawHit", "simHit"), ("cluster", "track")]


def links_name(name):
    """Name of the link collection that corresponds to an association collection."""
    return re.sub(r"Associations|Matches", "Links", name)


def read_fields(obj, group, fields):
    """Read fields of a podio branch as jagged arrays.

    Works for both TTree- and RNTuple-backed containers.
    """
    a = obj[group].arrays()
    if group in a.fields:
        # RNTuple: nested record.
        return [a[group][field] for field in fields]
    # TTree: dotted flat fields.
    return [a[f"{group}.{field}"] for field in fields]


def flat(array, dtype):
    return ak.to_numpy(ak.flatten(array, axis=None)).astype(dtype)


class Relations:
    """Access to the association and link collections in a podio file."""

    def __init__(self, file):
        self.events = file["events"]
        # TTree: keys of split branches include the name of the parent branch.
        self.keys = {key.split("/")[-1] for key in self.events.keys()}
        ids, names, types = read_fields(
            file["podio_metadata"], "events___CollectionTypeInfo", ["collectionID", "name", "dataType"])
        names = ak.flatten(names).to_list()
        self.names = dict(zip(flat(ids, np.int64).tolist(), names))
        self.types = dict(zip(names, ak.flatten(types).to_list()))

    def members(self, name):
        """Names of the two relations, or None if not a stored weighted relation."""
        if f"{name}.weight" in self.keys:
            for pair in RELATIONS:
                if all(f"_{name}_{member}" in self.keys for member in pair):
                    return pair
        return None

    def is_subset(self, name):
        return f"{name}_objIdx" in self.keys and re.search(r"Association|Link|Match", self.types[name])

    def is_truth(self, name):
        """Whether the collection relates to simulated objects."""
        return re.search(r"::MCReco\w+Association|edm4hep::(MCParticle|Sim\w+Hit)>", self.types[name])

    @cache
    def read(self, name):
        """Return (number of entries per event, relations, weights).

        The relations have columns: event, collectionID and index of the
        reconstructed object, collectionID and index of the simulated object.
        """
        weight, = read_fields(self.events, name, ["weight"])
        counts = ak.to_numpy(ak.num(weight))
        columns = [np.repeat(np.arange(len(counts)), counts)]
        for member in self.members(name):
            for column in read_fields(self.events, f"_{name}_{member}", ["collectionID", "index"]):
                columns.append(flat(column, np.int64))
        return counts, np.stack(columns, axis=1), flat(weight, np.float32)

    def read_subset(self, name):
        """Same as read, for a subset collection; None if a target is not stored."""
        ids, indices = read_fields(self.events, f"{name}_objIdx", ["collectionID", "index"])
        counts = ak.to_numpy(ak.num(ids))
        event = np.repeat(np.arange(len(counts)), counts)
        ids, indices = flat(ids, np.int64), flat(indices, np.int64)
        rows = np.zeros((len(ids), 5), dtype=np.int64)
        weights = np.zeros(len(ids), dtype=np.float32)
        for collection_id in np.unique(ids):
            target = self.names.get(int(collection_id))
            if target is None or self.members(target) is None:
                return None
            target_counts, target_rows, target_weights = self.read(target)
            offsets = np.cumsum(target_counts) - target_counts
            selected = ids == collection_id
            position = offsets[event[selected]] + indices[selected]
            rows[selected] = target_rows[position]
            weights[selected] = target_weights[position]
        return counts, rows, weights


def check_normalization(rows, weights):
    """Return a description of the problem, or None."""
    if len(weights) == 0:
        return None
    objects, inverse = np.unique(rows[:, :3], axis=0, return_inverse=True)
    inverse = inverse.reshape(-1)
    sums = np.bincount(inverse, weights=weights)
    # Written such that NaN is not accepted
    bad = ~(np.abs(sums - 1) <= TOLERANCE)
    bad[inverse[~(weights >= 0)]] = True
    if not bad.any():
        return None
    return (f"has {bad.sum()} out of {len(objects)} object(s) with weights that are negative or do not "
            f"sum to 1 (weights in [{weights.min():.4g}, {weights.max():.4g}], sums in "
            f"[{sums.min():.4g}, {sums.max():.4g}]), first at entry {objects[bad][0, 0]}")


def check_identity(assoc, link):
    """Return a description of the problem, or None."""
    # Compare the bits of the weights: exact, and valid for NaN
    entries = [Counter(map(tuple, np.column_stack([rows, weights.view(np.int32)]).tolist()))
               for _, rows, weights in (assoc, link)]
    only_assoc, only_link = entries[0] - entries[1], entries[1] - entries[0]
    if not only_assoc and not only_link:
        return None
    first = min(row[0] for row in [*only_assoc, *only_link])
    relations = [Counter(map(tuple, rows.tolist())) for _, rows, _ in (assoc, link)]
    kind = "weights" if relations[0] == relations[1] else "relations"
    return (f"have different {kind}: {only_assoc.total()} of {len(assoc[2])} and {only_link.total()} of "
            f"{len(link[2])} entries, respectively, are not in the other, first at entry {first}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("file", help="podio ROOT file")
    args = ap.parse_args()

    relations = Relations(uproot.open(args.file))
    errors = 0

    normalized = [n for n in sorted(relations.types) if relations.members(n) and relations.is_truth(n)]
    for name in normalized:
        _, rows, weights = relations.read(name)
        problem = check_normalization(rows, weights)
        if problem:
            known = links_name(name) in KNOWN_NORMALIZATION_ISSUES
            errors += not known
            print(f"{'KNOWN' if known else 'ERROR'}: collection {name} {problem}")

    pairs = 0
    for name in sorted(relations.types):
        other = links_name(name)
        if other == name or other not in relations.types:
            continue
        if relations.members(name) and relations.members(other):
            data = relations.read(name), relations.read(other)
        elif relations.is_subset(name) and relations.is_subset(other):
            data = relations.read_subset(name), relations.read_subset(other)
        else:
            continue
        if None in data:
            print(f"SKIPPED: subset collections {name} and {other} refer to collections that are not in the file")
            continue
        pairs += 1
        problem = check_identity(*data)
        if problem:
            errors += 1
            print(f"ERROR: collections {name} and {other} {problem}")

    print(f"\nChecked normalization of {len(normalized)} collections and identity of {pairs} pairs; "
          f"{errors} unexpected error(s) (known issues excluded).")
    if not normalized and not pairs:
        print("ERROR: no association or link collections found")
        errors += 1
    sys.exit(1 if errors else 0)


if __name__ == "__main__":
    main()
