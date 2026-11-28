# SPDX-License-Identifier: LGPL-3.0-or-later
"""BVTX wiring, converted from src/detectors/BVTX/BVTX.cc by src/python/tools/generate_wiring.py.

Values use dd4hep units (u, as in the C++ wiring) or edm4eic units (eu).
"""

from math import atan, cos, exp, log, pi, sin, sqrt, tan  # noqa: F401

from ..factories import digi, meta, tracking
from ..units import dd4hep as u  # noqa: F401
from ..units import edm4eic as eu  # noqa: F401

PLUGIN = "BVTX"


def configure(app, plugin=PLUGIN):
    timeResolution = 2 * eu.us

    with app.plugin(plugin):
        app.add(
            digi.SiliconTrackerDigi,
            "SiBarrelVertexRawHits",
            ["EventHeader", "VertexBarrelHits"],
            [
                "SiBarrelVertexRawHits",
                "SiBarrelVertexRawHitLinks",
                "SiBarrelVertexRawHitAssociations",
            ],
            threshold=0.54 * u.keV,
            timeResolution=timeResolution,
        )
        app.add(
            digi.RandomNoisePixel,
            "SiBarrelVertexNoiseRawHits",
            ["EventHeader"],
            ["SiBarrelVertexNoiseRawHits"],
            addNoise=True,
        )
        app.add(
            meta.CollectionCollector_RawTrackerHit,
            "SiBarrelVertexRawHitsWithNoise",
            ["SiBarrelVertexRawHits", "SiBarrelVertexNoiseRawHits"],
            ["SiBarrelVertexRawHitsWithNoise"],
        )
        app.add(
            tracking.TrackerHitReconstruction,
            "SiBarrelVertexRecHits",
            ["SiBarrelVertexRawHitsWithNoise"],
            ["SiBarrelVertexRecHits"],
            timeResolution=timeResolution,
        )
