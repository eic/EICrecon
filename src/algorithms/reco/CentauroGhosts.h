// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#pragma once

#include <fastjet/PseudoJet.hh>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <random>
#include <vector>

namespace eicrecon::centauro_ghosts {

/**
 * Ghost placement for jet areas of the Centauro algorithm (arXiv:2006.10751).
 *
 * In the Breit frame (virtual photon along -z, proton along +z), Centauro
 * maps each particle to the plane
 *
 *     (etabar cos(phi), etabar sin(phi)),   etabar = 2 pT / (E - pz),
 *
 * and uses the Euclidean distance in this plane: a jet is approximately a disc
 * of radius R. For a massless particle etabar = 2 tan(theta'/2), where theta'
 * is the polar angle with respect to the virtual photon, so the plane is the
 * stereographic projection of the unit sphere from the proton direction.
 * The current hemisphere is etabar < 2.
 *
 * The natural jet area for Centauro is therefore the area in the etabar plane
 * (dA = etabar detabar dphi), not the area in (y, phi). FastJet's
 * GhostedAreaSpec only places ghosts uniformly in (y, phi), so we provide
 * ghosts uniform in the etabar plane for ClusterSequenceActiveAreaExplicitGhosts.
 *
 * Layout: square lattice of cell area ghost_area in the etabar plane, with a
 * random offset (uniform within one cell) and a random rotation about the
 * photon axis, restricted to the disc etabar < etabar_max. Each ghost is also
 * displaced by a small random amount (fraction grid_scatter of the cell size,
 * as in fastjet's GhostedAreaSpec) to avoid exactly equal distances. All
 * random numbers come from the given (per-event) seed.
 *
 * With the random offset and rotation, the distribution of the ghost
 * positions is invariant under all translations, rotations and reflections of
 * the plane. Ghosts get light-cone weight w = E - pz equal up to a small
 * random scatter (not equal |p|): with E-scheme recombination, merging is a
 * w-weighted centroid in the etabar plane, so weights that depend on the
 * position would pull ghost clusters towards the photon axis.
 * Centauro distances and E-scheme recombination are invariant under
 * the same transformations, so the distribution of a jet's area does not
 * depend on where the jet lies in the plane, as long as the disc edge is far
 * enough away not to affect the clustering of the nearby ghosts. Numerically,
 * jet axes need etabar < etabar_max - 2R (the pure-ghost clusters next to a
 * jet have a size of order R); e.g. etabar_max = 2 + 2R covers the current
 * hemisphere. The expected number of ghosts is exactly
 * pi etabar_max^2 / ghost_area.
 *
 * Jets in the target region (axis etabar >~ etabar_max) collect few or no
 * ghosts: their area is biased low and is exactly 0 when the jet lies outside
 * the disc. An area of 0 therefore means "outside the ghost acceptance", not
 * a jet of zero size.
 *
 * A lattice is used rather than a quasi-random or spiral layout because the
 * active area of a C/A-like algorithm depends on the local arrangement of the
 * ghosts, not only on their density: the mean area of an isolated particle
 * varies by ~30% with position for a Vogel spiral, whose local pattern
 * changes with radius.
 */

/// Centauro's etabar in the Breit frame (CentauroPlugin(R) without gamma parameters)
inline double etabar(const fastjet::PseudoJet& p) { return 2.0 * p.perp() / (p.E() - p.pz()); }

/// Massless four-vector of magnitude p with the given etabar and phi in the Breit frame
inline fastjet::PseudoJet from_etabar(double etabar_value, double phi, double p) {
  const double theta_photon = 2.0 * std::atan(0.5 * etabar_value); // angle to the -z axis
  const double pt           = p * std::sin(theta_photon);
  const double pz           = -p * std::cos(theta_photon);
  return {pt * std::cos(phi), pt * std::sin(phi), pz, p};
}

/// Uniform double in [0, 1) from a 64-bit engine, identical across standard libraries
inline double uniform01(std::mt19937_64& rng) {
  return static_cast<double>(rng() >> 11) * 0x1.0p-53;
}

/// Expected number of ghosts in the disc etabar < etabar_max
inline double expected_n_ghosts(double etabar_max, double ghost_area) {
  return std::numbers::pi * etabar_max * etabar_max / ghost_area;
}

/**
 * Ghosts for one event: square lattice with cell area ghost_area, randomly
 * offset within a cell and randomly rotated about the photon axis, inside the
 * disc etabar < etabar_max; each ghost displaced by up to +-grid_scatter/2 of
 * the cell size. The number of ghosts varies by a few from event to event;
 * its expectation is expected_n_ghosts(etabar_max, ghost_area).
 * Ghosts carry user_index -1 and light-cone weight E - pz = ghost_w times a
 * random factor in [1 - w_scatter/2, 1 + w_scatter/2).
 */
inline std::vector<fastjet::PseudoJet> make_ghosts(double etabar_max, double ghost_area,
                                                   std::uint64_t seed, double grid_scatter = 1e-4,
                                                   double w_scatter = 0.2,
                                                   double ghost_w   = 1e-100) {
  std::mt19937_64 rng(seed);
  const double rotation = 2.0 * std::numbers::pi * uniform01(rng);
  const double offset_x = uniform01(rng);
  const double offset_y = uniform01(rng);
  const double c        = std::cos(rotation);
  const double s        = std::sin(rotation);
  const double d        = std::sqrt(ghost_area);
  const int m           = static_cast<int>(std::ceil(etabar_max / d)) + 1;

  std::vector<fastjet::PseudoJet> ghosts;
  for (int i = -m; i < m; ++i) {
    for (int j = -m; j < m; ++j) {
      // draw the scatter for every lattice site, so the random sequence does
      // not depend on which sites are selected
      const double x = (i + offset_x + grid_scatter * (uniform01(rng) - 0.5)) * d;
      const double y = (j + offset_y + grid_scatter * (uniform01(rng) - 0.5)) * d;
      const double w = ghost_w * (1.0 + w_scatter * (uniform01(rng) - 0.5));
      const double r = std::hypot(x, y);
      if (r >= etabar_max) {
        continue;
      }
      const double xr = c * x - s * y;
      const double yr = s * x + c * y;
      // E - pz = |p| (1 + cos theta') = 2 |p| / (1 + etabar^2 / 4)
      const double p = 0.5 * w * (1.0 + 0.25 * r * r);
      ghosts.push_back(from_etabar(r, std::atan2(yr, xr), p));
      ghosts.back().set_user_index(-1);
    }
  }
  return ghosts;
}

} // namespace eicrecon::centauro_ghosts
