#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 ePIC Collaboration
"""Fit and validate the event time from the primary vertex z (EventT0FromVertex).

Reads eicrecon output (edm4eic) with MCParticles, CentralTrackVertices and,
optionally, CentralTrackVerticesEventT0. The true event time and vertex are
those of the generated final-state particles (generatorStatus == 1), which in
beam-effects samples all share the collision vertex; the beam particles
(generatorStatus == 4) sit at t = 0, z = 0 and are not used.

  beam:     generator-level z-t correlation from HepMC3 tree files (no
            simulation needed): slope, spread at fixed z, bunch lengths
  fit:      fit t_true = offset + slope * z_reco (and z_true, for comparison)
            and print the EventT0FromVertex parameters
  validate: compare CentralTrackVerticesEventT0 with the true event time

Usage:
  event_t0_from_vertex.py beam     -n 50000 pythia8NCDIS_*_beamEffects_*.hepmc3.tree.root
  event_t0_from_vertex.py fit      -o plots/ rec_*.edm4eic.root
  event_t0_from_vertex.py validate -o plots/ rec_*.edm4eic.root
"""

import argparse
import json
import math
import pathlib

import awkward as ak
import numpy as np
import uproot
from scipy.stats import truncnorm

PS_PER_NS = 1000.0
C_MM_PER_NS = 299.792458


def select_primary(nassoc, chi2, ndf):
    """Same deterministic choice as EventT0FromVertex::selectPrimary, per event.

    Most associated particles, then lowest chi2/ndf (ndf <= 0 last), then lowest index.
    Returns an index array (-1 for events without vertices).
    """
    out = np.full(len(nassoc), -1, dtype=np.int64)
    for i, (n, c, d) in enumerate(zip(nassoc, chi2, ndf)):
        n = np.asarray(n)
        if len(n) == 0:
            continue
        c = np.asarray(c, dtype=np.float64)
        d = np.asarray(d, dtype=np.float64)
        red = np.where((d > 0) & np.isfinite(c), c / np.where(d > 0, d, 1.0), np.inf)
        # lexsort: last key is primary; index breaks remaining ties
        order = np.lexsort((np.arange(len(n)), red, -n))
        out[i] = order[0]
    return out


def read(files, with_t0):
    branches = [
        "MCParticles.generatorStatus",
        "MCParticles.time",
        "MCParticles.vertex.x",
        "MCParticles.vertex.y",
        "MCParticles.vertex.z",
        "CentralTrackVertices.position.z",
        "CentralTrackVertices.position.t",
        "CentralTrackVertices.positionError.zz",
        "CentralTrackVertices.chi2",
        "CentralTrackVertices.ndf",
        "CentralTrackVertices.associatedParticles_begin",
        "CentralTrackVertices.associatedParticles_end",
    ]
    if with_t0:
        branches += [
            "CentralTrackVerticesEventT0.position.z",
            "CentralTrackVerticesEventT0.position.t",
            "CentralTrackVerticesEventT0.positionError.tt",
            "CentralTrackVerticesEventT0.positionError.zz",
        ]
    arrays = []
    for f in files:
        with uproot.open(f) as rf:
            arrays.append(rf["events"].arrays(branches))
    return ak.concatenate(arrays)


def truth(a):
    """True collision time and vertex from the generatorStatus == 1 particles.

    Generator-level decays (e.g. K0S, Lambda) give status-1 daughters with
    displaced, later vertices, so the earliest status-1 particle is taken: it
    comes from the collision vertex. Also returns the fraction of status-1
    particles at that vertex time.
    """
    gs = a["MCParticles.generatorStatus"]
    fs = gs == 1
    t = a["MCParticles.time"][fs]
    z = a["MCParticles.vertex.z"][fs]
    x = a["MCParticles.vertex.x"][fs]
    ok = ak.num(t) > 0
    first = ak.argmin(t, axis=1, keepdims=True)
    t0 = ak.to_numpy(ak.fill_none(ak.firsts(t[first]), np.nan))
    z0 = ak.to_numpy(ak.fill_none(ak.firsts(z[first]), np.nan))
    x0 = ak.to_numpy(ak.fill_none(ak.firsts(x[first]), np.nan))
    at_primary = ak.to_numpy(ak.fill_none(ak.mean(abs(t - t0) < 1e-6, axis=1), np.nan))
    return t0, z0, x0, ak.to_numpy(ok), at_primary


def primary_vertex(a):
    nassoc = (
        a["CentralTrackVertices.associatedParticles_end"]
        - a["CentralTrackVertices.associatedParticles_begin"]
    )
    idx = select_primary(
        ak.to_list(nassoc),
        ak.to_list(a["CentralTrackVertices.chi2"]),
        ak.to_list(a["CentralTrackVertices.ndf"]),
    )
    has = idx >= 0
    sel = ak.Array([[i] if i >= 0 else [] for i in idx])

    def pick(branch):
        return ak.to_numpy(ak.fill_none(ak.firsts(a[branch][sel]), np.nan))

    return (
        has,
        pick("CentralTrackVertices.position.z"),
        pick("CentralTrackVertices.position.t"),
        pick("CentralTrackVertices.positionError.zz"),
        ak.to_numpy(ak.num(a["CentralTrackVertices.position.z"])),
    )


def robust_line_fit(x, y, nsigma=3.0, iterations=10):
    """Least-squares line with iterative n-sigma clipping of the residuals.

    sigma is the standard deviation of the kept residuals, used for clipping;
    width corrects it for the truncation, assuming Gaussian residuals.
    """
    mask = np.isfinite(x) & np.isfinite(y)
    for _ in range(iterations):
        slope, offset = np.polyfit(x[mask], y[mask], 1)
        res = y - (offset + slope * x)
        sigma = np.std(res[mask])
        new = mask & (np.abs(res) < nsigma * sigma)
        if new.sum() == mask.sum():
            break
        mask = new
    width = sigma / truncnorm(-nsigma, nsigma).std()
    # parameter uncertainties from the clipped sample
    n = mask.sum()
    xm = x[mask]
    sxx = np.sum((xm - xm.mean()) ** 2)
    eslope = width / math.sqrt(sxx)
    eoffset = width * math.sqrt(1.0 / n + xm.mean() ** 2 / sxx)
    return dict(
        offset=offset,
        slope=slope,
        sigma=sigma,
        width=width,
        offset_err=eoffset,
        slope_err=eslope,
        n=int(n),
        n_total=int(np.isfinite(x).sum()),
        mask=mask,
    )


def gauss_core(v, nsigma=2.0, iterations=10):
    """Mean and width of the Gaussian core (iterative +-nsigma truncation, corrected)."""
    v = v[np.isfinite(v)]
    mu, sd = np.median(v), np.std(v)
    for _ in range(iterations):
        m = np.abs(v - mu) < nsigma * sd
        mu, sd_trunc = v[m].mean(), v[m].std()
        # correct the width of a truncated Gaussian
        sd_new = sd_trunc / truncnorm(-nsigma, nsigma).std()
        if abs(sd_new - sd) < 1e-9 * max(sd, 1e-30):
            sd = sd_new
            break
        sd = sd_new
    try:
        from scipy.optimize import curve_fit

        lo, hi = mu - 3 * sd, mu + 3 * sd
        h, edges = np.histogram(v, bins=60, range=(lo, hi))
        xc = 0.5 * (edges[1:] + edges[:-1])

        def g(x, A, m_, s_):
            return A * np.exp(-0.5 * ((x - m_) / s_) ** 2)

        sel = (xc > mu - 2 * sd) & (xc < mu + 2 * sd)
        p, cov = curve_fit(
            g,
            xc[sel],
            h[sel],
            p0=(h.max(), mu, sd),
            sigma=np.sqrt(np.maximum(h[sel], 1)),
        )
        return dict(
            mean=p[1],
            sigma=abs(p[2]),
            mean_err=math.sqrt(cov[1, 1]),
            sigma_err=math.sqrt(cov[2, 2]),
            rms=float(np.std(v)),
            n=len(v),
        )
    except Exception:
        return dict(mean=mu, sigma=sd, mean_err=np.nan, sigma_err=np.nan, rms=float(np.std(v)), n=len(v))


def setup_mpl():
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    plt.rcParams.update({"figure.dpi": 110, "font.size": 10})
    return plt


def scatter_fit(plt, ax, x, y, fit, xlabel, ylabel, title):
    ax.hist2d(x[np.isfinite(x) & np.isfinite(y)], y[np.isfinite(x) & np.isfinite(y)], bins=80, cmap="viridis", cmin=1)
    if fit is not None:
        xs = np.linspace(np.nanpercentile(x, 0.5), np.nanpercentile(x, 99.5), 2)
        ax.plot(
            xs,
            fit["offset"] + fit["slope"] * xs,
            "r-",
            lw=1.2,
            label=f"t = {fit['offset'] * PS_PER_NS:.1f} ps + ({fit['slope'] * PS_PER_NS:.4f} ps/mm) z\n"
            f"residual width {fit['width'] * PS_PER_NS:.1f} ps",
        )
        ax.legend(loc="upper right", fontsize=8)
    ax.set_xlabel(xlabel)
    ax.set_ylabel(ylabel)
    ax.set_title(title, fontsize=10)


def hist_gauss(plt, ax, v, res, xlabel, title, unit_scale=1.0, unit=""):
    lo, hi = res["mean"] - 5 * res["sigma"], res["mean"] + 5 * res["sigma"]
    h, edges, _ = ax.hist(v * unit_scale, bins=80, range=(lo * unit_scale, hi * unit_scale), histtype="step", color="k")
    xs = np.linspace(lo, hi, 400)
    bw = (edges[1] - edges[0]) / unit_scale
    norm = len(v[(v > lo) & (v < hi)]) * bw / (res["sigma"] * math.sqrt(2 * math.pi))
    ax.plot(
        xs * unit_scale,
        norm * np.exp(-0.5 * ((xs - res["mean"]) / res["sigma"]) ** 2),
        "r-",
        label=f"mean {res['mean'] * unit_scale:.2f} {unit}\n"
        f"$\\sigma$ {res['sigma'] * unit_scale:.2f} {unit}\nRMS {res['rms'] * unit_scale:.2f} {unit}",
    )
    ax.legend(loc="upper right", fontsize=8)
    ax.set_xlabel(xlabel)
    ax.set_title(title, fontsize=10)


def cmd_fit(args):
    plt = setup_mpl()
    a = read(args.files, with_t0=False)
    t_true, z_true, x_true, ok, at_primary = truth(a)
    has, z_reco, t_vtx, zz, nvtx = primary_vertex(a)
    print(f"events: {len(a)}, with final-state truth: {ok.sum()}, with a reconstructed vertex: {has.sum()}")
    print(f"status-1 particles at the earliest vertex time: {np.nanmean(at_primary) * 100:.1f}% (mean over events)")
    print(f"pass-1 vertex time: mean {np.nanmean(t_vtx):.3g} ns, RMS {np.nanstd(t_vtx):.3g} ns (not used)")

    m_all = ok
    m = ok & has
    print(f"true t: RMS {np.std(t_true[m_all]) * PS_PER_NS:.1f} ps; true z: RMS {np.std(z_true[m_all]):.2f} mm")
    rho = np.corrcoef(z_true[m_all], t_true[m_all])[0, 1]
    print(f"true z-t correlation coefficient: {rho:.4f}")

    fit_true = robust_line_fit(z_true[m_all], t_true[m_all])
    fit_reco = robust_line_fit(z_reco[m], t_true[m])
    dz = z_reco[m] - z_true[m]
    dzres = gauss_core(dz)
    out = {}
    for name, f in (("t_true vs z_true", fit_true), ("t_true vs z_reco", fit_reco)):
        print(
            f"{name}: offset {f['offset'] * PS_PER_NS:.2f} +- {f['offset_err'] * PS_PER_NS:.2f} ps, "
            f"slope {f['slope'] * PS_PER_NS:.5f} +- {f['slope_err'] * PS_PER_NS:.5f} ps/mm "
            f"(= {f['slope'] * C_MM_PER_NS:.4f}/c), residual width {f['width'] * PS_PER_NS:.2f} ps, "
            f"kept {f['n']}/{f['n_total']}"
        )
        out[name] = {k: float(v) for k, v in f.items() if k != "mask"}
    print(
        f"z_reco - z_true: core mean {dzres['mean'] * 1e3:.1f} um, sigma {dzres['sigma'] * 1e3:.1f} um, "
        f"RMS {dzres['rms'] * 1e3:.1f} um"
    )
    out["z_reco - z_true"] = dzres
    r_true = t_true[m_all] - (fit_true["offset"] + fit_true["slope"] * z_true[m_all])
    r_reco = t_true[m] - (fit_reco["offset"] + fit_reco["slope"] * z_reco[m])
    g_true = gauss_core(r_true)
    g_reco = gauss_core(r_reco)
    out["residual core, true z"] = g_true
    out["residual core, reco z"] = g_reco
    print()
    print("EventT0FromVertex parameters (zReference = 0):")
    print(f"  timeOffset              = {fit_reco['offset']:.6f} ns")
    print(f"  timeVsZSlope            = {fit_reco['slope']:.6e} ns/mm")
    print(
        f"  intrinsicTimeResolution = {g_true['sigma']:.6f} +- {g_true['sigma_err']:.6f} ns"
        "   (Gaussian core of the true-z residuals)"
    )
    print(f"  (same with reconstructed z, incl. z resolution: {g_reco['sigma']:.6f} ns)")

    outdir = pathlib.Path(args.output)
    outdir.mkdir(parents=True, exist_ok=True)
    (outdir / "fit.json").write_text(json.dumps(out, indent=2, default=float))

    fig, axs = plt.subplots(2, 2, figsize=(11, 9))
    scatter_fit(plt, axs[0, 0], z_true[m_all], t_true[m_all] * 1.0, fit_true, "true vertex z [mm]", "true event time [ns]", "true t vs true z (beam z-t correlation)")
    scatter_fit(plt, axs[0, 1], z_reco[m], t_true[m], fit_reco, "reconstructed vertex z [mm]", "true event time [ns]", "true t vs reconstructed z (CentralTrackVertices)")
    hist_gauss(plt, axs[1, 0], r_true, g_true, "t_true - fit(z_true) [ps]", "residual, true z", PS_PER_NS, "ps")
    hist_gauss(plt, axs[1, 1], r_reco, g_reco, "t_true - fit(z_reco) [ps]", "residual, reconstructed z", PS_PER_NS, "ps")
    fig.tight_layout()
    fig.savefig(outdir / "fit_t_vs_z.png")

    fig, axs = plt.subplots(1, 3, figsize=(15, 4.5))
    axs[0].hist2d(z_true[m], z_reco[m], bins=80, cmin=1)
    axs[0].set_xlabel("true vertex z [mm]")
    axs[0].set_ylabel("reconstructed vertex z [mm]")
    axs[0].set_title("reconstructed z vs true z")
    hist_gauss(plt, axs[1], dz, dzres, "z_reco - z_true [um]", "vertex z residual", 1e3, "um")
    axs[2].hist(nvtx, bins=np.arange(-0.5, 10.5), histtype="step", color="k")
    axs[2].set_xlabel("CentralTrackVertices per event")
    axs[2].set_yscale("log")
    fig.tight_layout()
    fig.savefig(outdir / "fit_z_resolution.png")
    print(f"plots in {outdir}")


def cmd_validate(args):
    plt = setup_mpl()
    a = read(args.files, with_t0=True)
    t_true, z_true, x_true, ok, _ = truth(a)
    has_t0 = ak.to_numpy(ak.num(a["CentralTrackVerticesEventT0.position.t"]) > 0)
    t0 = ak.to_numpy(ak.fill_none(ak.firsts(a["CentralTrackVerticesEventT0.position.t"]), np.nan))
    tt = ak.to_numpy(ak.fill_none(ak.firsts(a["CentralTrackVerticesEventT0.positionError.tt"]), np.nan))
    z0 = ak.to_numpy(ak.fill_none(ak.firsts(a["CentralTrackVerticesEventT0.position.z"]), np.nan))
    nmax = ak.max(ak.num(a["CentralTrackVerticesEventT0.position.t"]))
    m = ok & has_t0
    print(f"events: {len(a)}, with t0: {has_t0.sum()} ({has_t0.mean() * 100:.1f}%), max t0 per event: {nmax}")
    sig = np.sqrt(tt)
    res = t0 - t_true
    pull = res / sig
    g_res = gauss_core(res[m])
    g_pull = gauss_core(pull[m])
    print(
        f"t0 - t_true: core mean {g_res['mean'] * PS_PER_NS:.2f} +- {g_res['mean_err'] * PS_PER_NS:.2f} ps, "
        f"sigma {g_res['sigma'] * PS_PER_NS:.2f} +- {g_res['sigma_err'] * PS_PER_NS:.2f} ps, RMS {g_res['rms'] * PS_PER_NS:.2f} ps"
    )
    print(
        f"pull: core mean {g_pull['mean']:.3f}, sigma {g_pull['sigma']:.3f}, RMS {g_pull['rms']:.3f}; "
        f"median sigma_t0 {np.median(sig[m]) * PS_PER_NS:.2f} ps"
    )
    for k in (3, 5):
        print(f"fraction |pull| > {k}: {np.mean(np.abs(pull[m]) > k) * 100:.2f}%")
    print(f"true t RMS (no t0 information): {np.std(t_true[ok]) * PS_PER_NS:.1f} ps")
    corr = {
        "z_reco vs z_true": np.corrcoef(z_true[m], z0[m])[0, 1],
        "z_reco vs t_true": np.corrcoef(t_true[m], z0[m])[0, 1],
        "t0 vs t_true": np.corrcoef(t_true[m], t0[m])[0, 1],
    }
    for k, v in corr.items():
        print(f"correlation {k}: {v:.4f}")

    outdir = pathlib.Path(args.output)
    outdir.mkdir(parents=True, exist_ok=True)
    summary = dict(residual=g_res, pull=g_pull, correlations=corr, n_events=len(a), n_t0=int(has_t0.sum()))
    (outdir / "validate.json").write_text(json.dumps(summary, indent=2, default=float))

    fig, axs = plt.subplots(2, 2, figsize=(11, 9))
    axs[0, 0].hist2d(t_true[m] * PS_PER_NS, t0[m] * PS_PER_NS, bins=80, cmin=1)
    lim = np.nanpercentile(np.abs(t_true[m]), 99.5) * PS_PER_NS
    axs[0, 0].plot([-lim, lim], [-lim, lim], "r--", lw=1)
    axs[0, 0].set_xlabel("true event time [ps]")
    axs[0, 0].set_ylabel("EventT0FromVertex t0 [ps]")
    axs[0, 0].set_title(f"t0 vs true time (correlation {corr['t0 vs t_true']:.3f})", fontsize=10)
    hist_gauss(plt, axs[0, 1], res[m], g_res, "t0 - t_true [ps]", "t0 residual", PS_PER_NS, "ps")
    hist_gauss(plt, axs[1, 0], pull[m], g_pull, "(t0 - t_true) / sigma_t0", "t0 pull")
    axs[1, 1].hist2d(z_true[m], res[m] * PS_PER_NS, bins=(60, 60), range=((np.nanpercentile(z_true[m], 0.5), np.nanpercentile(z_true[m], 99.5)), (-5 * g_res["sigma"] * PS_PER_NS, 5 * g_res["sigma"] * PS_PER_NS)), cmin=1)
    # profile
    bins = np.linspace(np.nanpercentile(z_true[m], 1), np.nanpercentile(z_true[m], 99), 16)
    idx = np.digitize(z_true[m], bins)
    xc, mu, sd = [], [], []
    rm = res[m]
    for i in range(1, len(bins)):
        sel = (idx == i) & (np.abs(rm - g_res["mean"]) < 5 * g_res["sigma"])
        if sel.sum() > 10:
            xc.append(0.5 * (bins[i - 1] + bins[i]))
            mu.append(rm[sel].mean() * PS_PER_NS)
            sd.append(rm[sel].std() * PS_PER_NS)
    axs[1, 1].errorbar(xc, mu, yerr=sd, fmt="ro", ms=3, label="mean, RMS (|res| < 5$\\sigma$)")
    axs[1, 1].legend(fontsize=8)
    axs[1, 1].set_xlabel("true vertex z [mm]")
    axs[1, 1].set_ylabel("t0 - t_true [ps]")
    axs[1, 1].set_title("t0 residual vs true z", fontsize=10)
    fig.tight_layout()
    fig.savefig(outdir / "validate_t0.png")

    fig, axs = plt.subplots(1, 3, figsize=(15, 4.5))
    axs[0].hist2d(z_true[m], z0[m], bins=80, cmin=1)
    axs[0].set_xlabel("true vertex z [mm]")
    axs[0].set_ylabel("reconstructed vertex z [mm]")
    axs[0].set_title(f"reco z vs true z (corr. {corr['z_reco vs z_true']:.4f})", fontsize=10)
    axs[1].hist2d(t_true[m] * PS_PER_NS, z0[m], bins=80, cmin=1)
    axs[1].set_xlabel("true event time [ps]")
    axs[1].set_ylabel("reconstructed vertex z [mm]")
    axs[1].set_title(f"reco z vs true t (corr. {corr['z_reco vs t_true']:.4f})", fontsize=10)
    axs[2].hist2d(t_true[m] * PS_PER_NS, t0[m] * PS_PER_NS, bins=80, cmin=1)
    axs[2].set_xlabel("true event time [ps]")
    axs[2].set_ylabel("t0 [ps]")
    axs[2].set_title(f"t0 vs true t (corr. {corr['t0 vs t_true']:.4f})", fontsize=10)
    fig.tight_layout()
    fig.savefig(outdir / "validate_correlations.png")
    print(f"plots in {outdir}")


def cmd_beam(args):
    """Generator-level z-t correlation of the collision vertex, one line per file."""
    print(
        "file | events | t RMS [ps] | z RMS [mm] | rho | slope [ps/mm] (x c) | offset [ps] "
        "| spread at fixed z [ps] | with x term [ps] | sigma_e, sigma_p [mm]"
    )
    for f in args.files:
        with uproot.open(f) as rf:
            a = rf["hepmc3_tree"].arrays(
                ["vertices.position.m_v1", "vertices.position.m_v3", "vertices.position.m_v4"],
                entry_stop=args.events,
            )
        # the first vertex is the collision vertex; HepMC3 positions are in mm, time as c*t
        x = ak.to_numpy(ak.firsts(a["vertices.position.m_v1"]))
        z = ak.to_numpy(ak.firsts(a["vertices.position.m_v3"]))
        t = ak.to_numpy(ak.firsts(a["vertices.position.m_v4"])) / C_MM_PER_NS
        c = np.cov(z, t)
        slope = c[0, 1] / c[0, 0]
        offset = t.mean() - slope * z.mean()
        res = t - (offset + slope * z)
        A = np.vstack([np.ones_like(z), z, x]).T
        p, *_ = np.linalg.lstsq(A, t, rcond=None)
        res_x = t - A @ p
        # z = (s_e + s_p)/2, t = -(s_p - s_e)/(2c) for bunch offsets s_e, s_p
        se2 = 2 * (c[0, 0] + c[0, 1] * C_MM_PER_NS)
        sp2 = 2 * (c[0, 0] - c[0, 1] * C_MM_PER_NS)
        print(
            f"{pathlib.Path(f).name} | {len(t)} | {t.std() * PS_PER_NS:.1f} | {z.std():.2f} | "
            f"{np.corrcoef(z, t)[0, 1]:.4f} | {slope * PS_PER_NS:.3f} ({slope * C_MM_PER_NS:+.3f}) | "
            f"{offset * PS_PER_NS:.2f} | {res.std() * PS_PER_NS:.1f} | {res_x.std() * PS_PER_NS:.1f} | "
            f"{math.sqrt(max(se2, 0)):.1f}, {math.sqrt(max(sp2, 0)):.1f}"
        )


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("mode", choices=["beam", "fit", "validate"])
    p.add_argument("files", nargs="+", help="eicrecon output files (beam: HepMC3 tree files)")
    p.add_argument("-o", "--output", default="event_t0_plots", help="output directory for plots")
    p.add_argument("-n", "--events", type=int, default=50000, help="beam: events per file")
    args = p.parse_args()
    {"beam": cmd_beam, "fit": cmd_fit, "validate": cmd_validate}[args.mode](args)


if __name__ == "__main__":
    main()
