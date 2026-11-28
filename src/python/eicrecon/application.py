# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Wouter Deconinck
"""Algorithm graph description and execution.

The graph is plain Python data until :meth:`Application.run`: nodes are recorded and checked
(config field names and types, input/output counts, duplicate outputs, dangling inputs, edge
types) at configure time, and only then are the factories handed to JANA. Wiring that depends on
the detector asks ``app.geometry``, which loads the geometry first (see eicrecon.geometry).
"""

from __future__ import annotations

import contextlib
import difflib
from collections.abc import Iterable
from dataclasses import dataclass, field

from . import _core
from .geometry import Geometry


class GraphError(Exception):
    """Raised for inconsistent graph definitions, before anything runs."""


@dataclass
class Node:
    plugin: str
    tag: str
    type: _core.FactoryType
    inputs: list[str]
    outputs: list[str]
    config: dict = field(default_factory=dict)
    input_types: list[str] = field(default_factory=list)
    output_types: list[str] = field(default_factory=list)

    @property
    def prefix(self) -> str:
        """Parameter prefix, as in C++: '<plugin>:<tag>'"""
        return f"{self.plugin}:{self.tag}" if self.plugin else self.tag


def _expand(slots, names, what, prefix):
    """Map collection names to (type, variadic) slots like JOmniFactory::PreInit does."""
    n_variadic = sum(1 for _, v in slots if v)
    n_fixed = len(slots) - n_variadic
    if n_variadic == 0:
        if len(names) != len(slots):
            raise GraphError(
                f"{prefix}: expected {len(slots)} {what} collection names, got {len(names)}"
            )
        return [t for t, _ in slots]
    n_var_names = len(names) - n_fixed
    if n_var_names < 0 or n_var_names % n_variadic:
        raise GraphError(
            f"{prefix}: {len(names)} {what} collection names cannot be distributed over "
            f"{n_fixed} fixed and {n_variadic} variadic slots"
        )
    per = n_var_names // n_variadic
    types = []
    for t, v in slots:
        types += [t] * (per if v else 1)
    return types


class Application:
    """An EICrecon job: parameters, C++ plugins (services, sources, writers) and factories."""

    def __init__(
        self,
        params: dict | None = None,
        event_sources: Iterable[str] = (),
        load_config_file: str = "",
        plugin_paths: Iterable[str] = (),
        geometry=None,
    ):
        self.params: dict[str, str] = {k: str(v) for k, v in (params or {}).items()}
        self.event_sources: list[str] = list(event_sources)
        self.load_config_file = load_config_file
        self.plugin_paths: list[str] = list(plugin_paths)
        self.plugins: list[str] = []
        # The graph. Nodes may be removed or replaced in place after add(); everything derived
        # from them (e.g. which node produces a collection) is recomputed when used.
        self.nodes: list[Node] = []
        self._plugin: str | None = None
        self._core: _core.Application | None = None
        self._geometry = geometry  # loaded on first use, unless given (e.g. a FakeGeometry)
        self._signatures: dict[str, dict] = {}
        self._defaults: dict[str, dict] = {}

    # -- geometry and parameters -------------------------------------------------------------
    def _core_app(self) -> _core.Application:
        """The JApplication of this job, created on first use"""
        if self._core is None:
            self._core = _core.Application(
                self.params, self.event_sources, self.load_config_file, self.plugin_paths
            )
        return self._core

    @property
    def geometry(self):
        """The detector geometry (eicrecon.geometry.Geometry), loaded on first use.

        Loading it provides the log and DD4hep services to the job, so the 'log' and 'dd4hep'
        plugins are then not loaded."""
        if self._geometry is None:
            self._geometry = Geometry(self._core_app())
        return self._geometry

    def parameter(self, key: str, default: str, description: str = "") -> str:
        """A string parameter of the wiring: registered with JANA (listed by -c, overridable with
        -P or a config file) with `default`, and its value returned."""
        if self._core is None and self._geometry is not None:
            # no JApplication (e.g. a FakeGeometry): -P values only
            return self.params.get(key, default)
        return self._core_app().default_parameter(key, default, description)

    # -- plugins ---------------------------------------------------------------------------
    def add_plugin(self, name: str) -> None:
        """Load a C++ JANA plugin (services, event sources, writers, unported detectors)."""
        if name not in self.plugins:
            self.plugins.append(name)

    @contextlib.contextmanager
    def plugin(self, name: str):
        """Group the factories added in this block under plugin `name`.

        The plugin name is part of the parameter prefix ('<plugin>:<tag>:<param>') and of the
        algorithm name used to seed per-event random numbers, so it must match the C++ plugin
        name for results and -P overrides to be identical.
        """
        previous, self._plugin = self._plugin, name
        try:
            yield self
        finally:
            self._plugin = previous

    # -- factories -------------------------------------------------------------------------
    def _producers(self, nodes: list[Node] | None = None) -> dict[str, tuple[Node, str]]:
        """Output collection name -> (producing node, type), from `nodes` (default: the graph)."""
        producers = {}
        for node in self.nodes if nodes is None else nodes:
            for name, typ in zip(node.outputs, node.output_types):
                if name in producers:
                    raise GraphError(
                        f"{node.prefix}: output '{name}' is already produced by "
                        f"{producers[name][0].prefix}"
                    )
                producers[name] = (node, typ)
        return producers

    def _signature(self, ftype):
        if ftype.name not in self._signatures:
            self._signatures[ftype.name] = ftype.signature()
            self._defaults[ftype.name] = ftype.config_defaults()
        return self._signatures[ftype.name], self._defaults[ftype.name]

    def add(self, ftype, tag: str, inputs: list[str], outputs: list[str], **config) -> Node:
        """Add one factory wiring (the Python equivalent of JOmniFactoryGeneratorT<T>)."""
        if self._plugin is None:
            raise GraphError(f"{tag}: add factories inside 'with app.plugin(name):'")
        node = self._make_node(self._plugin, ftype, tag, inputs, outputs, config)
        self._register(node)
        return node

    def _make_node(self, plugin, ftype, tag, inputs, outputs, config) -> Node:
        node = Node(plugin, tag, ftype, list(inputs), list(outputs), dict(config))
        sig, defaults = self._signature(ftype)

        for key in config:
            if key not in defaults:
                hint = difflib.get_close_matches(key, defaults.keys(), n=1)
                raise GraphError(
                    f"{node.prefix}: {ftype.name} has no config field '{key}'"
                    + (f" (did you mean '{hint[0]}'?)" if hint else "")
                )
        try:
            ftype.validate_config(node.config, node.prefix)
        except (TypeError, KeyError) as e:
            raise GraphError(str(e)) from None

        node.input_types = _expand(sig["inputs"], node.inputs, "input", node.prefix)
        node.output_types = _expand(sig["outputs"], node.outputs, "output", node.prefix)
        return node

    def _register(self, node: Node, nodes: list[Node] | None = None) -> None:
        """Append `node` to `nodes` (default: the graph) if its outputs are not produced yet."""
        nodes = self.nodes if nodes is None else nodes
        producers = self._producers(nodes)
        for name in node.outputs:
            if name in producers:
                raise GraphError(
                    f"{node.prefix}: output '{name}' is already produced by "
                    f"{producers[name][0].prefix}"
                )
        nodes.append(node)

    # -- checks ----------------------------------------------------------------------------
    def check(self, source_collections: Iterable[str] | None = None) -> list[str]:
        """Check that every input has a producer of the right type.

        Inputs without a producer in the Python graph are returned as 'external'. They are
        expected from the event source or from C++ plugins. If `source_collections` is
        given, an external input that is not in it raises GraphError, unless C++ plugins
        that may produce it are loaded (then it is only reported).
        """
        producers = self._producers()
        external = []
        errors = []
        for node in self.nodes:
            for name, typ in zip(node.inputs, node.input_types):
                if name in producers:
                    _, produced = producers[name]
                    if produced != typ:
                        errors.append(
                            f"{node.prefix}: input '{name}' has type {typ}, "
                            f"but is produced as {produced}"
                        )
                elif name not in external:
                    external.append(name)
        if source_collections is not None:
            known = set(source_collections)
            missing = [n for n in external if n not in known]
            if missing:
                close = {
                    n: difflib.get_close_matches(n, known | set(producers), n=1) for n in missing
                }
                msg = ", ".join(
                    f"'{n}'" + (f" (did you mean '{close[n][0]}'?)" if close[n] else "")
                    for n in missing
                )
                errors.append(f"inputs not produced by the graph or the source: {msg}")
        if errors:
            raise GraphError("\n".join(errors))
        return external

    def to_dot(self) -> str:
        """Graphviz rendering of the Python part of the graph."""
        producers = self._producers()
        lines = ["digraph eicrecon {", "  rankdir=LR;", "  node [shape=box];"]
        for node in self.nodes:
            lines.append(f'  "{node.prefix}" [label="{node.tag}\\n{node.type.name}"];')
            for name in node.inputs:
                src = producers.get(name)
                if src:
                    lines.append(f'  "{src[0].prefix}" -> "{node.prefix}" [label="{name}"];')
                else:
                    lines.append(f'  "{name}" [shape=ellipse];')
                    lines.append(f'  "{name}" -> "{node.prefix}";')
        lines.append("}")
        return "\n".join(lines)

    # -- execution -------------------------------------------------------------------------
    def build(
        self, load_config_file: str = "", plugin_paths: Iterable[str] = ()
    ) -> _core.Application:
        """Hand the plugins and factories to the JApplication (created now, unless loading the
        geometry already created it)."""
        self.check()
        if load_config_file or plugin_paths:
            if self._core is not None:
                raise GraphError(
                    "load_config_file and plugin_paths must be given to Application() when the "
                    "wiring uses the geometry"
                )
            self.load_config_file = load_config_file or self.load_config_file
            self.plugin_paths += list(plugin_paths)
        params = dict(self.params)
        # Defaults of the eicrecon executable, unless set with -P
        params.setdefault("jana:timeout", "180")
        params.setdefault("jana:warmup_timeout", "180")
        plugins = list(self.plugins)
        if params.get("plugins"):
            plugins += [p for p in params["plugins"].split(",") if p and p not in plugins]
        if isinstance(self._geometry, Geometry):
            # their services were provided when the geometry was loaded
            plugins = [p for p in plugins if p not in ("log", "dd4hep")]
        params["plugins"] = ",".join(plugins)
        core = self._core_app()
        # The parameters as they are now (the wiring may have changed them since the JApplication
        # was created); command line values take precedence over a config file, as in eicrecon
        for key, value in params.items():
            core.set_parameter(key, value)
        # Defaults of the eicrecon executable, unless set on the command line or in a config file
        core.set_default_parameter("jana:timeout", "180")
        core.set_default_parameter("jana:warmup_timeout", "180")
        # plugins_to_ignore may also come from the config file, which is only read now: skip
        # the Python factories of ignored plugins, as JANA skips ignored C++ plugins
        ignored = set((core.get_parameter("plugins_to_ignore") or "").split(","))
        for node in self.nodes:
            if node.plugin in ignored:
                continue
            core.add_factory(
                node.type, node.plugin, node.tag, node.inputs, node.outputs, node.config
            )
        return core

    def _close(self) -> None:
        """Close the JApplication; a later build creates a new one (and loads the geometry
        again, which DD4hep does not support within one process)"""
        if self._core is not None:
            self._core.close()
            self._core = None
        if isinstance(self._geometry, Geometry):
            self._geometry = None

    def capture_wiring(
        self, load_config_file: str = "", plugin_paths: Iterable[str] = ()
    ) -> list[dict]:
        """Initialize the job and return every factory wiring that was instantiated: from Python
        nodes and from C++ plugins alike, with effective plugin names and config values."""
        from .factories import import_all

        import_all()
        core = self.build(load_config_file, plugin_paths)
        capture = _core.WiringCapture()
        try:
            capture.start()
            core.initialize()
        finally:
            capture.stop()
            records = capture.records()
            self._close()
        return sorted(records, key=lambda r: (r["plugin"], r["tag"]))

    def run(
        self,
        mode: str = "run",
        load_config_file: str = "",
        dump_config_file: str = "jana.config",
        plugin_paths: Iterable[str] = (),
        benchmark: bool = False,
    ) -> int:
        """Run or inspect the job.

        mode: 'run', 'benchmark', 'dump-configs' (write all parameters to `dump_config_file`),
        'configs' (print all parameters) or 'list-factories' (print all factories).
        benchmark: with mode 'configs', also list the benchmarking parameters (eicrecon -c -b).
        """
        if mode == "list-factories":
            # quiet plugin loading, as eicrecon -L does
            self.params.setdefault("log:off", "JPluginLoader,JArrowProcessingController,JArrow")
        core = self.build(load_config_file, plugin_paths)
        try:
            if mode == "configs":
                core.initialize()
                if benchmark:
                    core.register_benchmark_parameters()
                print_table(
                    ["Name", "Value", "Description"], core.parameters(), max_width=[0, 32, 0]
                )
                return 0
            if mode == "list-factories":
                core.initialize()
                print("\nList all the factories:\n")
                print_table(["Plugin", "Object name", "Tag"], core.factories())
                if core.get_parameter("podio:print_type_table") in ("1", "true", "True"):
                    core.open_podio_sources()
                return 0
            if mode == "run":
                # unknown parameters are errors when running (as in eicrecon)
                core.set_default_parameter("jana:parameter_strictness", "2")
            return core.execute(mode, dump_config_file)
        finally:
            self._close()


def print_table(header, rows, max_width=None):
    """Print rows as an aligned text table. Columns wider than max_width[i] (if > 0) do not
    widen the column, but are printed in full."""
    rows = [tuple(str(c) for c in r) for r in rows]
    widths = []
    for i, h in enumerate(header):
        cells = [len(r[i]) for r in rows]
        if max_width and max_width[i] > 0:
            cells = [c for c in cells if c <= max_width[i]]
        widths.append(max([len(h)] + cells))

    def line(cells):
        out = []
        for i, c in enumerate(cells):
            out.append(c if i == len(cells) - 1 else c.ljust(widths[i]))
        return " | ".join(out).rstrip()

    print(line(header))
    print("-+-".join("-" * w for w in widths))
    for r in rows:
        print(line(r))
