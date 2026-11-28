# SPDX-License-Identifier: LGPL-3.0-or-later
"""MPGD wiring, ported by hand from the former C++ InitPlugin.

The barrel MPGDs are digitized either as pixels (SiliconTrackerDigi) or as 2D strips
(MPGDTrackerDigi), depending on the geometry (constants <name>_2DStrip) or on the parameter
MPGD:SiFactoryPattern (hexadecimal: bit 0 InnerMPGDBarrel, bit 1 MPGDOuterBarrel; a set bit
selects pixel digitization). The endcaps do not depend on the geometry.

Values use dd4hep units (u, as in the C++ wiring) or edm4eic units (eu).
"""

from ..factories import digi, tracking
from ..units import dd4hep as u
from ..units import edm4eic as eu

PLUGIN = "MPGD"

MPGD_NAMES = ["InnerMPGDBarrel", "MPGDOuterBarrel"]


def _strip_resolution(geometry, phi_z):
    """Strip resolution (phi or z) of the barrel micromegas, from the geometry or 150 um"""
    name = ["MMumResolutionPhi", "MMumResolutionZ"][phi_z]
    value = geometry.constant_double(name)
    return 150 * u.um if value is None else value


def _strip_numbers(geometry, readout, names):
    """Numbers of strips, from the geometry constants `names`"""
    numbers = []
    for name in names:
        n = geometry.constant_int(name)
        if n is None:
            raise ValueError(
                f'MPGD "{readout}": Error retrieving #channels from XML: '
                f'no "{name}" constant found.'
            )
        numbers.append(n)
    return numbers


def configure(app, plugin=PLUGIN):
    mpgdTimeResolution = 20 * eu.ns

    with app.plugin(plugin):
        pattern = 0x3  # full-scale SiliconTrackerDigi
        for i, name in enumerate(MPGD_NAMES):
            if app.geometry.constant_int(name + "_2DStrip") == 1:
                pattern &= ~(1 << i)
        pattern_str = app.parameter(
            "MPGD:SiFactoryPattern",
            "",
            'Hexadecimal Pattern of MPGDs digitized via "SiliconTrackerDigi"',
        )
        if pattern_str:
            try:
                pattern = int(pattern_str, 16)
            except ValueError as e:
                raise ValueError(
                    f'Option "MPGD:SiFactoryPattern": Error ("{e}") parsing input '
                    f"string: '{pattern_str}'."
                ) from None

        # "MPGDBarrel" (CyMBaL)
        if pattern & 0x1:
            app.add(
                digi.SiliconTrackerDigi,
                "MPGDBarrelRawHits",
                ["EventHeader", "MPGDBarrelHits"],
                ["MPGDBarrelRawHits", "MPGDBarrelRawHitLinks", "MPGDBarrelRawHitAssociations"],
                threshold=100 * u.eV,
                timeResolution=mpgdTimeResolution,
            )
            app.add(
                tracking.TrackerHitReconstruction,
                "MPGDBarrelRecHits",
                ["MPGDBarrelRawHits"],
                ["MPGDBarrelRecHits"],
                timeResolution=mpgdTimeResolution,
            )
        else:
            resolutions = [_strip_resolution(app.geometry, 0), _strip_resolution(app.geometry, 1)]
            app.add(
                digi.MPGDTrackerDigi,
                "MPGDBarrelRawHits",
                ["EventHeader", "MPGDBarrelHits"],
                ["MPGDBarrelRawHits", "MPGDBarrelRawHitLinks", "MPGDBarrelRawHitAssociations"],
                readout="MPGDBarrelHits",
                threshold=100 * u.eV,
                timeResolution=mpgdTimeResolution,
                gain=10000,
                stripNumbers=_strip_numbers(
                    app.geometry, "MPGDBarrelHits", ["MMnStripsPhi", "MMnStripsZ"]
                ),
                stripResolutions=resolutions,
                hasDeadZone=True,
            )
            app.add(
                tracking.MPGDHitReconstruction,
                "MPGDBarrelRecHits",
                ["MPGDBarrelRawHits"],
                ["MPGDBarrelRecHits"],
                readout="MPGDBarrelHits",
                timeResolution=mpgdTimeResolution,
                stripResolutions=resolutions,
            )

        # "OuterMPGDBarrel"
        if pattern & 0x2:
            app.add(
                digi.SiliconTrackerDigi,
                "OuterMPGDBarrelRawHits",
                ["EventHeader", "OuterMPGDBarrelHits"],
                [
                    "OuterMPGDBarrelRawHits",
                    "OuterMPGDBarrelRawHitLinks",
                    "OuterMPGDBarrelRawHitAssociations",
                ],
                threshold=100 * u.eV,
                timeResolution=mpgdTimeResolution,
            )
            app.add(
                tracking.TrackerHitReconstruction,
                "OuterMPGDBarrelRecHits",
                ["OuterMPGDBarrelRawHits"],
                ["OuterMPGDBarrelRecHits"],
                timeResolution=mpgdTimeResolution,
            )
        else:
            n = _strip_numbers(app.geometry, "OuterMPGDBarrelHits", ["MPGDOuterBarrelnStrips"])[0]
            app.add(
                digi.MPGDTrackerDigi,
                "OuterMPGDBarrelRawHits",
                ["EventHeader", "OuterMPGDBarrelHits"],
                [
                    "OuterMPGDBarrelRawHits",
                    "OuterMPGDBarrelRawHitLinks",
                    "OuterMPGDBarrelRawHitAssociations",
                ],
                readout="OuterMPGDBarrelHits",
                threshold=100 * u.eV,
                timeResolution=mpgdTimeResolution,
                gain=10000,
                stripNumbers=[n, n],
                stripResolutions=[150 * u.um, 150 * u.um],
                hasDeadZone=False,
            )
            app.add(
                tracking.MPGDHitReconstruction,
                "OuterMPGDBarrelRecHits",
                ["OuterMPGDBarrelRawHits"],
                ["OuterMPGDBarrelRecHits"],
                readout="OuterMPGDBarrelHits",
                timeResolution=mpgdTimeResolution,
                stripResolutions=[150 * u.um, 150 * u.um],
            )

        # "BackwardMPGDEndcap" and "ForwardMPGDEndcap"
        for name in ["BackwardMPGDEndcap", "ForwardMPGDEndcap"]:
            app.add(
                digi.SiliconTrackerDigi,
                f"{name}RawHits",
                ["EventHeader", f"{name}Hits"],
                [f"{name}RawHits", f"{name}RawHitLinks", f"{name}RawHitAssociations"],
                threshold=100 * u.eV,
                timeResolution=mpgdTimeResolution,
            )
            app.add(
                tracking.TrackerHitReconstruction,
                f"{name}RecHits",
                [f"{name}RawHits"],
                [f"{name}RecHits"],
                timeResolution=mpgdTimeResolution,
            )
