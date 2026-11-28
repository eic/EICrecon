# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Wouter Deconinck
"""Typed config values: the C++ structs inside factory configs, as Python classes.

Config fields that are structs (e.g. a nested readout config), containers of structs, or
variants of structs (e.g. the target surfaces of a track propagation) take instances of these
classes, which ``eicrecon.factories.<domain>`` provides for every struct type in the configs of
its factories::

    from eicrecon.factories import tracking

    tracking.CylinderSurfaceConfig(id="BarrelDIRC_ID", rmin="BarrelDIRC_rmin", ...)

Field names are checked when the value is made, fields left out keep the C++ defaults, and the
value says which struct it is (for variants). Plain dicts are still accepted.
"""

from __future__ import annotations

import difflib


class ConfigStruct(dict):
    """A value of a C++ config struct: a dict of its fields, tagged with the struct name."""

    struct_name: str = ""
    defaults: dict = {}

    def __init__(self, **fields):
        unknown = [k for k in fields if k not in self.defaults]
        if unknown:
            hints = []
            for k in unknown:
                close = difflib.get_close_matches(k, self.defaults, n=1)
                hints.append(f"'{k}'" + (f" (did you mean '{close[0]}'?)" if close else ""))
            raise TypeError(f"{self.struct_name} has no field " + ", ".join(hints))
        super().__init__(type=self.struct_name, **fields)

    def __getattr__(self, name):
        if name in self.defaults:
            return self.get(name, self.defaults[name])
        raise AttributeError(f"{self.struct_name} has no field '{name}'")

    def __repr__(self):
        fields = ", ".join(f"{k}={v!r}" for k, v in self.items() if k != "type")
        return f"{self.struct_name}({fields})"


def struct_class(name: str, defaults: dict) -> type:
    """A ConfigStruct subclass for the C++ struct `name` with fields and defaults `defaults`"""
    fields = ", ".join(f"{k}={v!r}" for k, v in defaults.items())
    return type(
        name,
        (ConfigStruct,),
        {
            "struct_name": name,
            "defaults": dict(defaults),
            "__doc__": f"C++ config struct {name}; defaults: {fields}",
            "__module__": __name__,
        },
    )
