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

  /// Use the event t0 vertex, when given, as the seed time and its variance.
  /// Off by default: t0 from the vertex z assumes the collision happened at
  /// the bunch crossing at t = 0, and a tight prior at the wrong time makes the
  /// time-aware CKF drop the timing hits. Without it the seed time is open.
  bool useEventT0 = false;

  /// Time uncertainty [ns] of a seed without an event t0, uncorrelated with
  /// the other parameters. The default leaves the time open, as in
  /// TrackSeeding. Must be positive.
  float timeErrorWithoutT0 = 2000. * edm4eic::unit::ns;

  /// Without an event t0, keep the input track's time variance and its
  /// correlations (scaled by covarianceInflation) instead of
  /// timeErrorWithoutT0, but only when the PDG hypothesis is unchanged: a
  /// time fitted with another hypothesis is biased.
  bool keepTrackTimeVariance = false;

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
