// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#pragma once

#include <Acts/EventData/ParticleHypothesis.hpp>
#include <optional>

namespace eicrecon {

/// Map a PDG code to the Acts particle hypothesis used in track finding and fitting.
///
/// The sign of the PDG code is dropped: Acts keeps the absolute PDG code in the hypothesis,
/// and the sign of the charge comes from the sign of q/p. Only singly charged species that
/// live long enough to cross the tracker are supported: e (11), mu (13), pi (211), K (321)
/// and p (2212). Their absolute charge of 1 matches the unit charge that the seeders assume
/// when they compute q/p, so q/p and the momentum stay consistent.
///
/// @return the hypothesis, or std::nullopt for PDG 0 (no hypothesis) and for any code that
///         is not supported (neutral particles, nuclei, short-lived or multiply charged states)
inline std::optional<Acts::ParticleHypothesis> particleHypothesisFromPdg(int pdg) {
  switch (pdg) {
  case 11:
  case -11:
    return Acts::ParticleHypothesis::electron();
  case 13:
  case -13:
    return Acts::ParticleHypothesis::muon();
  case 211:
  case -211:
    return Acts::ParticleHypothesis::pion();
  case 321:
  case -321:
    return Acts::ParticleHypothesis::kaon();
  case 2212:
  case -2212:
    return Acts::ParticleHypothesis::proton();
  default:
    return std::nullopt;
  }
}

} // namespace eicrecon
