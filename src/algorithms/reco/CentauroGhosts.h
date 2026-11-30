// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#pragma once

#include <fastjet/PseudoJet.hh>
#include <cmath>
#include <cstddef>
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
 * Layout: square grid of cell area ghost_area in the etabar plane, restricted
 * to the disc etabar < etabar_max, with a small random displacement of each
 * ghost (fraction grid_scatter of the cell size, as in fastjet's
 * GhostedAreaSpec) to avoid exactly equal distances, and rotated by a random
 * angle about the photon axis. All random numbers come from the given seed.
 *
 * A grid is used because the active area of a C/A-like algorithm such as
 * Centauro depends on the local arrangement of the ghosts, not only on their
 * density. Layouts whose local pattern varies across the plane (e.g. a Vogel
 * spiral) make the mean area depend on the jet position; a lattice has the
 * same local pattern everywhere. The random rotation restores azimuthal
 * symmetry about the photon axis on average.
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

/// Number of grid cells (centres) inside the disc etabar < etabar_max
inline std::size_t n_ghosts(double etabar_max, double ghost_area) {
  const double d = std::sqrt(ghost_area);
  const int m    = static_cast<int>(std::ceil(etabar_max / d));
  std::size_t n  = 0;
  for (int i = -m; i < m; ++i) {
    for (int j = -m; j < m; ++j) {
      if (std::hypot((i + 0.5) * d, (j + 0.5) * d) < etabar_max) {
        ++n;
      }
    }
  }
  return n;
}

/**
 * Ghosts for one event: square grid with cell area ghost_area inside
 * etabar < etabar_max (selected on the undisplaced cell centres, so the
 * number of ghosts is n_ghosts(etabar_max, ghost_area) for every seed),
 * displaced by up to +-grid_scatter/2 of the cell size and rotated by a
 * random angle about the photon axis.
 * Ghosts carry user_index -1 and momentum magnitude ghost_p.
 */
inline std::vector<fastjet::PseudoJet> make_ghosts(double etabar_max, double ghost_area,
                                                   std::uint64_t seed, double grid_scatter = 1e-4,
                                                   double ghost_p = 1e-100) {
  std::mt19937_64 rng(seed);
  const double rotation = 2.0 * std::numbers::pi * uniform01(rng);
  const double c        = std::cos(rotation);
  const double s        = std::sin(rotation);
  const double d        = std::sqrt(ghost_area);
  const int m           = static_cast<int>(std::ceil(etabar_max / d));

  std::vector<fastjet::PseudoJet> ghosts;
  for (int i = -m; i < m; ++i) {
    for (int j = -m; j < m; ++j) {
      if (std::hypot((i + 0.5) * d, (j + 0.5) * d) >= etabar_max) {
        continue;
      }
      const double x  = (i + 0.5 + grid_scatter * (uniform01(rng) - 0.5)) * d;
      const double y  = (j + 0.5 + grid_scatter * (uniform01(rng) - 0.5)) * d;
      const double xr = c * x - s * y;
      const double yr = s * x + c * y;
      ghosts.push_back(from_etabar(std::hypot(xr, yr), std::atan2(yr, xr), ghost_p));
      ghosts.back().set_user_index(-1);
    }
  }
  return ghosts;
}

} // namespace eicrecon::centauro_ghosts
