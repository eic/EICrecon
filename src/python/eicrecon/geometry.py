# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Wouter Deconinck
"""The detector geometry, as seen by the wiring: ``app.geometry``.

The geometry is loaded (by the DD4hep service) when the wiring first asks for it, before any
factory is created, so that wiring that depends on the geometry is plain Python::

    if app.geometry.constant_int("EcalEndcapP_Homogeneous_ScFi") == 2:
        app.add(...)

Values are in dd4hep units. ``handle`` is passed to C++ helpers in the factory modules that
compute config values from the geometry (e.g. ``eicrecon.factories.pid.rich_configs``).
"""

from __future__ import annotations

from . import _core


class Geometry:
    """The geometry of a job, loaded by its JApplication (``_core.Application``)."""

    def __init__(self, core: _core.Application):
        self._core = core
        self.handle = core.load_geometry()

    def constant_int(self, name: str) -> int | None:
        """Integer constant from the geometry, or None if it is not defined"""
        return self._core.constant_int(name)

    def constant_double(self, name: str) -> float | None:
        """Floating-point constant from the geometry (dd4hep units), or None if not defined"""
        return self._core.constant_double(name)

    def readout_segmentation_type(self, readout: str) -> str | None:
        """Segmentation type of a readout (e.g. 'CartesianGridXY'), or None if there is none"""
        return self._core.readout_segmentation_type(readout)


class FakeGeometry:
    """A geometry of given constants and segmentations, for tests and for graph checks without a
    detector: ``Application(geometry=FakeGeometry({...}))``. C++ helpers see no detector."""

    def __init__(self, constants: dict | None = None, segmentations: dict | None = None):
        self.constants = dict(constants or {})
        self.segmentations = dict(segmentations or {})
        self.handle = _core.AppHandle()

    def constant_int(self, name: str) -> int | None:
        value = self.constants.get(name)
        return None if value is None else int(value)

    def constant_double(self, name: str) -> float | None:
        value = self.constants.get(name)
        return None if value is None else float(value)

    def readout_segmentation_type(self, readout: str) -> str | None:
        return self.segmentations.get(readout)
