// Created by Dmitry Romanov
// Subject to the terms in the LICENSE file found in the top-level directory.
//

#pragma once

#include <Acts/Definitions/Units.hpp>
#include <cstddef>
#include <ios>
#include <istream>
#include <ostream>
#include <string>
#include <vector>

namespace eicrecon {

// Measurement selector cuts: eta bins, chi2 and #sourcelinks per surface cutoffs
struct MeasurementSelectorCuts {
  std::vector<double> etaBins                    = {};
  std::vector<double> chi2CutOff                 = {15.};
  std::vector<std::size_t> numMeasurementsCutOff = {10};
  // If true, chi2CutOff applies to 1D measurements and is converted to the cut with the same
  // p-value for measurements of higher dimension (requires Acts >= 48.5)
  bool chi2CutPerDimension = false;
};

// Cuts for the sensitive surfaces of one DD4hep detector, optionally restricted to a
// single Acts layer
struct SurfaceCuts {
  std::string detector;
  std::size_t layer            = 0; // Acts layer ID, 0 for all layers
  MeasurementSelectorCuts cuts = {};
};

struct CKFTrackingConfig {
  // Cuts applied to all surfaces not matched by surfaceCuts
  MeasurementSelectorCuts defaultCuts = {};

  // Per-detector cuts overriding defaultCuts
  std::vector<SurfaceCuts> surfaceCuts = {};

  std::size_t numMeasurementsMin = 4;

  /// PDG code of the particle hypothesis assigned to the initial track parameters, used for
  /// material effects during propagation. Sign is ignored. Default: charged pion.
  /// With useSeedParticleHypothesis, this is the fallback for seeds without a usable PDG code.
  int particleHypothesisPdg = 211;

  /// Use the particle hypothesis carried by each seed (TrackSeed.params.pdg) when it is set and
  /// supported (|PDG| of e, mu, pi, K or p); otherwise use particleHypothesisPdg. Seeds from
  /// TrackSeeding, TrackParamTruthInit and B0TrackSeeding leave the PDG code at 0, so they keep
  /// the default hypothesis.
  bool useSeedParticleHypothesis = true;

  // --- Per-branch stopping for the CKF ---
  // A branch whose fit has diverged keeps inflating its covariance until it
  // overflows double precision and produces a NaN chi2. ACTS's default branch
  // stopper never stops, so nothing contains this. A branch is dropped once
  // the filtered variance of q/p exceeds this limit, or is no longer positive.
  // The default sits midway between the variance a seed asserts (0.1) and what
  // a diverged fit reaches (1e10 and up); it corresponds to a sigma(q/p) that
  // is already many times |q/p| for any track worth keeping.
  // See the implementation in CKFTracking.cc.
  double maxQOverPVariance = 1e5 / (Acts::UnitConstants::GeV * Acts::UnitConstants::GeV);

  /// Readouts whose measurements include time (in addition to loc0 and loc1) in the calibrated
  /// measurements; all other measurements use loc0 and loc1 only. Empty: no time at all.
  std::vector<std::string> timeReadouts = {};

  /// Smoother applied to the found tracks. Both give the same result in exact arithmetic.
  enum class Smoother {
    /// Inverts the full predicted covariance of every track state, which loses positive
    /// definiteness when a parameter is poorly constrained
    GainMatrix,
    /// Modified Bryson-Frazier: only inverts the residual covariance of the measurements
    Mbf,
  } smoother = Smoother::Mbf;
};

inline std::istream& operator>>(std::istream& in, CKFTrackingConfig::Smoother& smoother) {
  std::string s;
  in >> s;
  if (s == "gain_matrix") {
    smoother = CKFTrackingConfig::Smoother::GainMatrix;
  } else if (s == "mbf") {
    smoother = CKFTrackingConfig::Smoother::Mbf;
  } else {
    in.setstate(std::ios::failbit); // Set the fail bit if the input is not valid
  }
  return in;
}

inline std::ostream& operator<<(std::ostream& out, const CKFTrackingConfig::Smoother& smoother) {
  switch (smoother) {
  case CKFTrackingConfig::Smoother::GainMatrix:
    out << "gain_matrix";
    break;
  case CKFTrackingConfig::Smoother::Mbf:
    out << "mbf";
    break;
  default:
    out.setstate(std::ios::failbit);
  }
  return out;
}

} // namespace eicrecon
