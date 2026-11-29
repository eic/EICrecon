// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#pragma once

#include <fastjet/PseudoJet.hh>
#include <cmath>
#include <cstddef>
#include <numbers>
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
 * Layout: Vogel (golden-angle) spiral filling the disc etabar < etabar_max,
 *     r_i   = etabar_max * sqrt((i + 1/2) / N),
 *     phi_i = i * pi * (3 - sqrt(5)),
 * which gives equal area pi etabar_max^2 / N per ghost, a smooth disc edge
 * and no exactly equal pairwise distances, without random numbers.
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

/// Number of ghosts for a disc of radius etabar_max and a requested area per ghost
inline std::size_t n_ghosts(double etabar_max, double ghost_area) {
  const double n = std::round(std::numbers::pi * etabar_max * etabar_max / ghost_area);
  return n < 1 ? 1 : static_cast<std::size_t>(n);
}

/// Exact area per ghost for N ghosts in a disc of radius etabar_max
inline double ghost_area(double etabar_max, std::size_t n) {
  return std::numbers::pi * etabar_max * etabar_max / static_cast<double>(n);
}

/// Polar coordinates (etabar, phi) of ghost i of a Vogel spiral with N ghosts
struct Polar {
  double etabar;
  double phi;
};
inline Polar vogel(std::size_t i, std::size_t n, double etabar_max) {
  const double golden_angle = std::numbers::pi * (3.0 - std::sqrt(5.0));
  return {etabar_max * std::sqrt((static_cast<double>(i) + 0.5) / static_cast<double>(n)),
          static_cast<double>(i) * golden_angle};
}

/**
 * Ghosts of a Vogel spiral, rotated by phi_offset about the photon axis and,
 * if mirror is set, reflected phi -> -phi (applied before the rotation).
 * A per-event offset and mirror flag restore the statistical azimuthal
 * rotation and reflection symmetry that a single fixed spiral breaks.
 * Ghosts carry user_index -1 and momentum magnitude ghost_p.
 */
inline std::vector<fastjet::PseudoJet> make_ghosts(double etabar_max, std::size_t n,
                                                   double phi_offset = 0.0, bool mirror = false,
                                                   double ghost_p = 1e-100) {
  std::vector<fastjet::PseudoJet> ghosts;
  ghosts.reserve(n);
  for (std::size_t i = 0; i < n; ++i) {
    const auto [eb, phi] = vogel(i, n, etabar_max);
    ghosts.push_back(from_etabar(eb, (mirror ? -phi : phi) + phi_offset, ghost_p));
    ghosts.back().set_user_index(-1);
  }
  return ghosts;
}

} // namespace eicrecon::centauro_ghosts
