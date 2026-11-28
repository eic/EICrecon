# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Wouter Deconinck
"""What this build was compiled with, and the requirements of the plugin wiring.

``build_info()`` returns the versions of EICrecon and of the libraries the build was compiled
against, from eicrecon._core and the factory modules, e.g. ``{"jana": (2, 4, 3), "irt2": None,
...}``; a dependency the build does not have is None. A plugin's wiring module declares what it
needs, e.g. ``REQUIRES = {"irt2": (2, 2)}`` (IRT2 >= 2.2); the default graph skips plugins whose
requirements are not met (see ``missing``). ``eicrecon --build-info`` prints the table.
"""

from __future__ import annotations

import functools


@functools.lru_cache(maxsize=1)
def build_info() -> dict:
    """{name: version tuple, version string or None} for this build"""
    from . import _core
    from .factories import import_all

    info = dict(_core.build_info())
    for module in import_all():
        info.update(getattr(module, "build_info", {}))
    return info


def missing(requires: dict, info: dict | None = None) -> list[str]:
    """The requirements in `requires` ({name: minimum version tuple, or None for any version})
    that this build (or `info`) does not meet, as readable strings"""
    info = build_info() if info is None else info
    unmet = []
    for name, minimum in requires.items():
        have = info.get(name)
        if have is None:
            unmet.append(f"{name} (not in this build)")
        elif minimum is not None and tuple(have[: len(minimum)]) < tuple(minimum):
            want = ".".join(str(v) for v in minimum)
            got = ".".join(str(v) for v in have)
            unmet.append(f"{name} >= {want} (this build has {got})")
    return unmet


def require(plugin: str, requires: dict) -> None:
    """Raise GraphError if this build does not meet `requires` (for wiring called directly)"""
    unmet = missing(requires) if requires else []
    if unmet:
        from .application import GraphError

        raise GraphError(f"{plugin} needs {', '.join(unmet)}")


def version_string(value) -> str:
    """A build_info value as text"""
    if value is None:
        return "not in this build"
    if isinstance(value, tuple):
        return ".".join(str(v) for v in value)
    return str(value)
