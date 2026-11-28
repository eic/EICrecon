# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Wouter Deconinck
"""Tests of the eicrecon Python frontend that need no geometry or input file.

Run by ctest (t_python_frontend) against the package assembled in the build tree.
"""

import contextlib
import io
import sys

import eicrecon
from eicrecon import Application, GraphError
from eicrecon.cli import UsageError, main, parse_args
from eicrecon.factories import calorimetry as calo

failures = []


def check(name, condition, detail=""):
    print(("PASS " if condition else "FAIL ") + name + (f": {detail}" if detail else ""))
    if not condition:
        failures.append(name)


def raises(fn, exc=GraphError, contains=""):
    try:
        fn()
    except exc as e:
        return contains in str(e), str(e)
    return False, "no exception"


# --- factory introspection -----------------------------------------------------------------
sig = calo.CalorimeterHitDigi.signature()
check(
    "signature inputs",
    [t for t, _ in sig["inputs"]] == ["edm4hep::EventHeader", "edm4hep::SimCalorimeterHit"],
    sig["inputs"],
)
defaults = calo.CalorimeterHitDigi.config_defaults()
check("config defaults reflect all fields", {"eRes", "threshold", "readout"} <= set(defaults))
check("config default values", defaults["readoutType"] == "simple", defaults["readoutType"])

# --- units come from C++ ---------------------------------------------------------------------
u = eicrecon.units
check("dd4hep units", u.dd4hep.mm == 0.1 and u.dd4hep.GeV == 1.0)
check("edm4eic units", u.edm4eic.mm == 1.0 and u.edm4eic.MeV == 1e-3)

# --- configure-time checks -------------------------------------------------------------------
app = Application()
with app.plugin("T"):
    app.add(calo.CalorimeterHitReco, "ARecHits", ["ARawHits"], ["ARecHits"], readout="A")
    ok, msg = raises(
        lambda: app.add(
            calo.CalorimeterHitDigi, "X", ["EventHeader", "H"], ["a", "b", "c"], threshld=1.0
        ),
        contains="'threshold'",
    )
    check("unknown config field suggests a match", ok, msg)
    ok, msg = raises(
        lambda: app.add(
            calo.CalorimeterHitDigi, "X", ["EventHeader", "H"], ["a", "b", "c"], capADC="lots"
        ),
        contains="unsigned int",
    )
    check("wrong config type", ok, msg)
    ok, msg = raises(
        lambda: app.add(calo.CalorimeterHitDigi, "X", ["H"], ["a", "b", "c"]),
        contains="expected 2 input",
    )
    check("wrong input count", ok, msg)
    ok, msg = raises(
        lambda: app.add(calo.CalorimeterHitReco, "Y", ["ARawHits"], ["ARecHits"]),
        contains="already produced",
    )
    check("duplicate output", ok, msg)
    app.add(calo.CalorimeterIslandCluster, "Isl", ["ARawHits"], ["AProto"])
    app.add(
        calo.CalorimeterHitDigi,
        "ARaw",
        ["EventHeader", "AHits"],
        ["ARawHits", "ARawHitLinks", "ARawHitAssociations"],
    )
ok, msg = raises(app.check, contains="produced as edm4hep::RawCalorimeterHit")
check("edge type mismatch", ok, msg)
ok, msg = raises(
    lambda: Application().add(calo.CalorimeterHitReco, "Z", ["a"], ["b"]), contains="app.plugin"
)
check("factories need a plugin name", ok, msg)

# --- ported detector ------------------------------------------------------------------------
from eicrecon.plugins import B0ECAL as b0ecal  # noqa: E402

app = Application()
b0ecal.configure(app)
check("B0ECAL external inputs", app.check() == ["EventHeader", "B0ECalHits"], app.check())
check("B0ECAL prefix", app.nodes[0].prefix == "B0ECAL:B0ECalRawHits", app.nodes[0].prefix)
ok, msg = raises(
    lambda: app.check(source_collections=["EventHeader", "B0ECalHitz"]),
    contains="did you mean 'B0ECalHitz'",
)
check("dangling input", ok, msg)

# --- geometry-dependent wiring: plain Python with app.geometry --------------------------------
from eicrecon.geometry import FakeGeometry  # noqa: E402
from eicrecon.plugins import FEMC, FHCAL, MPGD  # noqa: E402

check("the geometry is loaded only when the wiring asks for it", app._core is None)


def femc_digi(constants):
    app = Application(geometry=FakeGeometry(constants))
    FEMC.configure(app)
    return [n for n in app.nodes if n.tag == "EcalEndcapPRawHits"]


digi = femc_digi({})
check("FEMC without the model constant: homogeneous", digi and "fields" not in digi[0].config)
digi = femc_digi({"EcalEndcapP_Homogeneous_ScFi": 2})
check("FEMC ScFi model", digi and digi[0].config.get("fields") == ["fiber_x", "fiber_y"])
check("FEMC unknown model: no digitization", femc_digi({"EcalEndcapP_Homogeneous_ScFi": 3}) == [])


def fhcal_types(segmentation):
    app = Application(geometry=FakeGeometry(segmentations=segmentation))
    FHCAL.configure(app)
    return {n.type.name for n in app.nodes if n.tag.startswith("HcalEndcapPInsert")}


check(
    "FHCAL insert tiles: island clustering",
    "CalorimeterIslandCluster" in fhcal_types({"HcalEndcapPInsertHits": "NoSegmentation"}),
)
check("FHCAL insert cells: HEXPLIT", "HEXPLIT" in fhcal_types({}))


def mpgd_barrel_digi(constants, params=None):
    app = Application(params, geometry=FakeGeometry(constants))
    MPGD.configure(app)
    return {n.tag: n.type.name for n in app.nodes if n.tag.endswith("BarrelRawHits")}


check(
    "MPGD barrels without strip constants: pixels",
    set(mpgd_barrel_digi({}).values()) == {"SiliconTrackerDigi"},
    mpgd_barrel_digi({}),
)
strips = {
    "InnerMPGDBarrel_2DStrip": 1,
    "MMnStripsPhi": 1000,
    "MMnStripsZ": 1000,
}
check(
    "MPGD inner barrel with 2D strips",
    mpgd_barrel_digi(strips).get("MPGDBarrelRawHits") == "MPGDTrackerDigi",
    mpgd_barrel_digi(strips),
)
check(
    "MPGD:SiFactoryPattern overrides the geometry",
    mpgd_barrel_digi(strips, {"MPGD:SiFactoryPattern": "0x3"}).get("MPGDBarrelRawHits")
    == "SiliconTrackerDigi",
)

# --- default graph and plugins_to_ignore ----------------------------------------------------
from eicrecon import default  # noqa: E402

app = Application({"plugins_to_ignore": "B0ECAL,janatop"}, geometry=FakeGeometry())
default.configure(app)
check("ignored ported detector is not wired", not [n for n in app.nodes if n.plugin == "B0ECAL"])
check("ignored C++ plugin is not loaded", "janatop" not in app.plugins)
app = Application({"plugins_to_ignore": "default,foo"})
default.configure(app)
check("'default' ignores all defaults", not app.plugins and not app.nodes)
check(
    "'default' is not passed to JANA",
    app.params["plugins_to_ignore"] == "foo",
    app.params["plugins_to_ignore"],
)
app = Application({"plugins_to_ignore": "default", "plugins": "log,dd4hep,BEMC,janatop"})
default.configure(app)
check(
    "-Pplugins wires Python plugins and loads JANA plugins",
    {n.plugin for n in app.nodes} == {"BEMC"} and app.params.get("plugins") == "log,dd4hep,janatop",
    ({n.plugin for n in app.nodes}, app.params.get("plugins")),
)

# --- full default graph: every plugin wired from Python --------------------------------------
from eicrecon.plugins import python_module  # noqa: E402

app = Application(geometry=FakeGeometry())
default.configure(app)
external = app.check()
check(
    "all default factory plugins have Python wiring",
    all(
        python_module(p)
        for p in ["BEMC", "tracking", "reco", "particle_flow", "RICH-IRT", "global_pid_lut"]
    ),
)
check(
    "default graph has no C++ factory plugins",
    not set(app.plugins) & {"BEMC", "EEMC", "tracking", "reco", "pid", "global_pid_lut"},
    app.plugins,
)
check("default graph wires most factories statically", len(app.nodes) > 300, len(app.nodes))
check(
    "geometry-dependent plugins are wired directly",
    {"FEMC", "FHCAL", "MPGD", "DRICH"} <= {n.plugin for n in app.nodes},
)
check(
    "RICH-IRT wires nothing without a detector",
    not [n for n in app.nodes if n.plugin == "RICH-IRT"],
)
check(
    "external inputs are simulation collections",
    {"EventHeader", "MCParticles", "EcalBarrelScFiHits"} <= set(external),
    external[:10],
)

# --- typed config values ---------------------------------------------------------------------
from eicrecon.factories import digi, meta, tracking  # noqa: E402
from eicrecon.wiring import compare_wiring  # noqa: E402

surface = tracking.CylinderSurfaceConfig(id="BarrelDIRC_ID", rmin="DIRC_rmin")
check(
    "typed config value repr",
    repr(surface) == "CylinderSurfaceConfig(id='BarrelDIRC_ID', rmin='DIRC_rmin')",
    repr(surface),
)
ok, msg = raises(lambda: tracking.CylinderSurfaceConfig(rmn="x"), TypeError, "did you mean 'rmin'")
check("typed config value checks field names", ok, msg)
app = Application()
with app.plugin("T"):
    app.add(
        tracking.TrackPropagation,
        "Proj",
        ["Tracks", "States", "ActsTracks"],
        ["Proj"],
        target_surfaces=[surface, tracking.DiscSurfaceConfig(id="EcalEndcapN_ID")],
    )
    # a struct that is not a variant alternative also accepts its own "type" tag
    app.add(
        digi.CALOROCDigitization,
        "Calo",
        ["Pulses"],
        ["CaloHits", "CaloPulses"],
        caloroc=digi.CalorimeterCALOROCReadoutConfig(dyRangeLowGainADC=2500.0),
    )
    # numbers for string fields (expressions such as sampFrac) are written exactly
    app.add(calo.CalorimeterHitReco, "Rec", ["Raw"], ["Rec"], sampFrac=0.998)
check("typed config values are accepted", len(app.nodes) == 3)

split = meta.GeometrySplit_TrackerHit([[1, 0]], "TaggerTrackerHits", ["module", "layer"])
check(
    "split functions describe how they were made",
    split.exact and split.description.startswith("GeometrySplit_TrackerHit([[1, 0]]"),
    split.description,
)


def wiring(description):
    function = {"cpp_function": "F", "description": description, "exact": True}
    return [{"plugin": "P", "tag": "T", "config": {"function": function}}]


unverified = []
check("equal exact functions", compare_wiring(wiring("S([1])"), wiring("S([1])"), unverified) == [])
check("exact functions are verified", unverified == [], unverified)
check("different exact functions", compare_wiring(wiring("S([1])"), wiring("S([2])")) != [])

# --- build info and requirements -----------------------------------------------------------
from eicrecon import requirements  # noqa: E402
from eicrecon.plugins import RICH_IRT  # noqa: E402

info = {"irt2": None, "acts": (47, 7, 0)}
check(
    "missing requirement",
    requirements.missing({"irt2": (2, 2)}, info) == ["irt2 (not in this build)"],
)
check(
    "too old",
    requirements.missing({"acts": (48,)}, info) == ["acts >= 48 (this build has 47.7.0)"],
)
check("requirements met", requirements.missing({"acts": (47, 7)}, info) == [])
check("any version", requirements.missing({"acts": None}, info) == [])
ok, msg = raises(lambda: requirements.require("X", {"nothing": None}), GraphError, "X needs")
check("require raises GraphError", ok, msg)
built = requirements.build_info()
check("build info has JANA and IRT2", "jana" in built and "irt2" in built, built)
check("RICH-IRT declares IRT2 >= 2.2", RICH_IRT.REQUIRES == {"irt2": (2, 2)})
check("--build-info flag", "build-info" in parse_args(["--build-info"]).flags)
check("-i flag", "build-info" in parse_args(["-i"]).flags)

# --- command line ---------------------------------------------------------------------------
o = parse_args(["-Pnthreads=4", "-Pnthreads=8", "-l", "my.config", "-d", "-L", "in.root"])
check("first -P wins (as in eicrecon)", o.params == {"nthreads": "4"}, o.params)
check("-l takes a file", o.load_config_file == "my.config")
check(
    "-d without file",
    o.dump_config_file == "jana.config" and o.sources == ["in.root"],
    (o.dump_config_file, o.sources),
)
check("flags", {"loadconfigs", "dumpconfigs", "list-factories"} <= o.flags, o.flags)
o = parse_args(["--graph", "g.py", "--capture-wiring=w.json", "x.root"])
check("graph options", o.graph == "g.py" and o.capture == "w.json" and o.sources == ["x.root"])
ok, msg = raises(lambda: parse_args(["-Pnoequals"]), exc=UsageError, contains="-Pkey=value")
check("malformed -P", ok, msg)
ok, msg = raises(lambda: parse_args(["--bogus"]), exc=UsageError, contains="--bogus")
check("unknown flag", ok, msg)
check("no arguments shows usage", "help" in parse_args([]).flags)

out = io.StringIO()
with contextlib.redirect_stdout(out):
    rc = main(["--check"])
check("--check on default graph", rc == 0 and "B0ECalHits" in out.getvalue(), out.getvalue())
out = io.StringIO()
with contextlib.redirect_stdout(out):
    rc = main(["-v"])
check("--version", rc == 0 and "EICrecon version" in out.getvalue(), out.getvalue())

print(f"{len(failures)} failures")
sys.exit(1 if failures else 0)
