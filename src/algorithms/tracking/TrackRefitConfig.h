// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#pragma once

#include <edm4eic/unit_system.h>
#include <cstddef>
#include <string>
#include <vector>

namespace eicrecon {

struct TrackRefitConfig {

  /// PDG used when no PID input gives one; 0 keeps the particle hypothesis of the input track.
  /// Sign is ignored.
  int defaultPdg = 0;

  /// Use the truth PDG from the track-MCParticle links when they are given (the MCParticle
  /// with the largest weight). For validation and as an upper bound; it takes precedence over
  /// the reconstructed-particle PID.
  bool useTruthPID = false;

  /// Factor applied to the [loc0, loc1, phi, theta, q/p] block of the covariance of the starting
  /// parameters (the fitted parameters of the input track at its reference surface), so that the
  /// refit does not count the measurements twice; correlations are kept.
  double covarianceInflation = 100.;

  /// Time uncertainty of the starting parameters of tracks with time measurements. The fitted
  /// time of the input track holds only for its own hypothesis: at the reference surface it is
  /// off by the path length times the change in 1/velocity, up to ns for slow protons, so the
  /// refit starts from an uninformative time instead (the default is the time error of the
  /// TrackSeeding seeds). Tracks without time measurements keep their input time and variance.
  double initialTimeError = 2000. * edm4eic::unit::ns;

  /// Refit only the tracks whose particle hypothesis changes; the others are copied unchanged.
  bool skipUnchangedHypothesis = false;

  /// What to do with a track whose refit fails: false keeps the input track unchanged (with its
  /// original hypothesis), so that the output stays aligned with the input; true drops it.
  bool dropFailedTracks = false;

  /// Fitter for electron hypotheses (|PDG| 11): "kf" (Kalman filter) or "gsf" (Gaussian-sum
  /// filter, which models bremsstrahlung as a Bethe-Heitler mixture). All other hypotheses use
  /// the Kalman filter. The default is the Kalman filter: for 2 GeV electrons in the central
  /// tracker the GSF nearly doubles the width of the core and does not reduce the low-momentum tail.
  std::string electronFitter = "kf";

  /// Maximum number of components of the GSF mixture
  std::size_t gsfMaxComponents = 12;

  /// GSF components below this weight are dropped
  double gsfWeightCutoff = 1.e-4;

  /// How the GSF mixture is reduced to the single set of parameters of the track:
  /// "maxweight" (parameters of the component with the largest weight, covariance of the
  /// mixture), "mean" (mean and covariance of the mixture), or "maxweightcomponent" (parameters
  /// and covariance of the component with the largest weight). The mixture covariance includes
  /// the bremsstrahlung tails, so it is much wider than the core of the momentum resolution.
  std::string gsfMergeMethod = "maxweight";

  /// Readouts whose measurements include time (in addition to loc0 and loc1) in the calibrated
  /// measurements, as for CKFTracking; use the same list as the pass that found the tracks.
  std::vector<std::string> timeReadouts = {};
};

} // namespace eicrecon
