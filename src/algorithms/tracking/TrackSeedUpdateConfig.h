// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#pragma once

#include <edm4eic/unit_system.h>

namespace eicrecon {

struct TrackSeedUpdateConfig {

  /// Factor applied to the [loc0, loc1, phi, theta, q/p] block of the track
  /// covariance (variances and covariances, so correlations are kept). Values
  /// above 1 keep the next CKF pass from counting the same measurements twice.
  float covarianceInflation = 100.;

  /// Time uncertainty [ns] of a seed without an event t0. A value <= 0 keeps
  /// the input track's time variance (scaled by covarianceInflation).
  float timeErrorWithoutT0 = 0. * edm4eic::unit::ns;

  /// Propagate the event t0 from the vertex to the track perigee along the
  /// track direction, with the velocity of the PDG hypothesis.
  bool propagateT0ToPerigee = true;

  /// Use the truth PDG from the track-MCParticle links when they are given.
  /// For validation and as an upper bound; it takes precedence over the
  /// reconstructed-particle PID.
  bool useTruthPID = false;

  /// PDG used when no PID input gives one; 0 keeps the input track's PDG.
  int defaultPdg = 0;
};

} // namespace eicrecon
