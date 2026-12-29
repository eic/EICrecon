// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2023 - 2026, Joe Osborn, Dmitry Romanov, Wouter Deconinck

#pragma once

#include <cstddef>
#include <cmath>
#include <ios>
#include <istream>
#include <limits>
#include <numbers>
#include <ostream>
#include <string>
#include <utility>

#include <Acts/Definitions/Units.hpp>
#include <Acts/Seeding/SeedConfirmationRangeConfig.hpp>
namespace eicrecon {

/// Unified configuration for TrackSeeding algorithm.
/// Supports both Acts::SeedFinderOrthogonal and Acts Seeding2 API
///
/// The algorithm selects the appropriate implementation based on seedingMethod configuration:
/// - SeedingMethod::Auto: Seeding2 when available, otherwise Orthogonal
/// - SeedingMethod::Seeding2: Forces Seeding2
/// - SeedingMethod::Orthogonal: Forces Orthogonal
///
/// Most parameters work for both implementations. Some parameters are specific to one implementation
/// and are documented accordingly.
struct TrackSeedingConfig {

  //////////////////////////////////////////////////////////////////////////
  /// METHOD SELECTION

  enum class SeedingMethod {
    /// Automatic selection based on Acts version
    Auto,

    /// Force Seeding2 method (modern triplet seeding with KD-tree)
    Seeding2,

    /// Force Orthogonal method (legacy orthogonal seeding)
    Orthogonal
  };

  /// Seeding method to use (auto, seeding2, or orthogonal)
  SeedingMethod seedingMethod = SeedingMethod::Seeding2;

  //////////////////////////////////////////////////////////////////////////
  /// GEOMETRY / ACCEPTANCE PARAMETERS

  /// Maximum r of measurements used for seeding
  float rMax = 440. * Acts::UnitConstants::mm;
  /// Minimum r of measurements used for seeding
  float rMin = 33. * Acts::UnitConstants::mm;
  /// Maximum z of measurements used for seeding
  float zMax = 1700. * Acts::UnitConstants::mm;
  /// Minimum z of measurements used for seeding
  float zMin = -1500. * Acts::UnitConstants::mm;
  /// Minimum phi for seeding (Seeding2 only)
  float phiMin = -std::numbers::pi_v<float>;
  /// Maximum phi for seeding (Seeding2 only)
  float phiMax = std::numbers::pi_v<float>;

  //////////////////////////////////////////////////////////////////////////
  /// DOUBLET PARAMETERS

  /// Generic minimum radial distance between doublet space points.
  /// Used by Seeding2 and Orthogonal seed-filters and as initial construction-time
  /// value for specialized top/bottom doublet windows.
  float deltaRMin = 10. * Acts::UnitConstants::mm;

  /// Minimum radial distance for top (outer) space point doublets.
  /// Allows independent tuning of top doublet constraints.
  /// Initialized from deltaRMin at construction time.
  /// If deltaRMin is overridden via parameters, set this explicitly as needed.
  float deltaRMinTopSP = deltaRMin;

  /// Maximum radial distance for top (outer) space point doublets.
  /// Allows independent tuning of top doublet constraints.
  float deltaRMaxTopSP = 450. * Acts::UnitConstants::mm;

  /// Minimum radial distance for bottom (inner) space point doublets.
  /// Allows independent tuning of bottom doublet constraints.
  /// Initialized from deltaRMin at construction time.
  /// If deltaRMin is overridden via parameters, set this explicitly as needed.
  float deltaRMinBottomSP = deltaRMin;

  /// Maximum radial distance for bottom (inner) space point doublets.
  /// Allows independent tuning of bottom doublet constraints.
  float deltaRMaxBottomSP = 200. * Acts::UnitConstants::mm;

  /// Minimum z-distance between doublet space points (Seeding2 only)
  /// Note: Cannot use infinity due to JANA2 parameter bug that converts inf->0
  float deltaZMin = -std::numeric_limits<float>::max();
  /// Maximum z-distance between doublet space points (Seeding2 only)
  /// Note: Cannot use infinity due to JANA2 parameter bug that converts inf->0
  float deltaZMax = std::numeric_limits<float>::max();

  /// Maximum impact parameter allowed for doublet/seed candidates
  float impactMax = 3. * Acts::UnitConstants::mm;

  /// Enable interaction-point cut on doublet compatibility (Seeding2 only)
  bool interactionPointCut = false;

  /// Minimum z of collision region
  float collisionRegionMin = -250. * Acts::UnitConstants::mm;
  /// Maximum z of collision region
  float collisionRegionMax = 250. * Acts::UnitConstants::mm;

  /// Maximum cotTheta for doublet/seed candidates (equivalent to eta = 4)
  float cotThetaMax = 1.0 / tan(2. * atan(exp(-4.0)));

  /// Shrink the phi range for middle space points
  float deltaPhiMax = 0.085;

  /// Helix cut tolerance for doublet compatibility (Seeding2 only)
  float helixCutTolerance = 1.0;

  //////////////////////////////////////////////////////////////////////////
  /// TRIPLET PARAMETERS

  /// Minimum pT for seeding (GeV)
  float minPt = (100. * Acts::UnitConstants::MeV) / (1.0 / tan(2. * atan(exp(-4.0))));
  /// Number of sigmas of scattering angle to consider
  float sigmaScattering = 5.0;
  /// Average radiation lengths per seed
  float radLengthPerSeed = 0.1;
  /// Tolerance parameter for strip module compatibility (Seeding2 only)
  float toleranceParam = 1.1 * Acts::UnitConstants::mm;

  /// Maximum difference between the polar angles of the bottom-middle and the
  /// middle-top seed segments in the r-z plane, |atan2(dr,dz)_BM - atan2(dr,dz)_MT|.
  /// The default reproduces the hard-coded 5 mrad alignment cut of
  /// Acts::SeedFinderOrthogonal, which Seeding2 does not apply on its own; without it
  /// Seeding2 produces ~50% more (isolated, low-momentum) seeds that do not lead to tracks.
  /// Applied as an Acts::ITripletSeedCuts::singleSeedCut in the triplet filter.
  /// Set to a value <= 0 to disable. (Seeding2 only: Orthogonal always applies 5 mrad.)
  float deltaThetaMax = 0.005 * Acts::UnitConstants::rad;

  /// Tolerance of the measurement term of the Acts r-z segment compatibility cut, in
  /// standard deviations. Acts accepts |dcotTheta| up to sqrt(error2 + scattering2), where
  /// sigmaScattering only scales the scattering term, so without this the measurement part
  /// is a 1 sigma window. Applied by scaling the space point variances; it is not a
  /// correction to the hit errors themselves, which match the residuals. (Seeding2 only.)
  float hitErrorScale = 1.0;

  //////////////////////////////////////////////////////////////////////////
  /// MIDDLE SPACE POINT REGION

  /// Minimum r for middle space point
  float rMinMiddle = 20. * Acts::UnitConstants::mm;
  /// Maximum r for middle space point
  float rMaxMiddle = 400. * Acts::UnitConstants::mm;

  /// Use variable middle SP r range derived from SP extent (Seeding2 only)
  bool useVariableMiddleSPRange = false;
  float deltaRMiddleMinSPRange  = 10. * Acts::UnitConstants::mm;
  float deltaRMiddleMaxSPRange  = 10. * Acts::UnitConstants::mm;

  /// Min/max z for middle space points (Seeding2 only)
  std::pair<float, float> zOutermostLayers{-1500. * Acts::UnitConstants::mm,
                                           1700. * Acts::UnitConstants::mm};

  //////////////////////////////////////////////////////////////////////////
  /// SEED FILTER PARAMETERS

  float deltaInvHelixDiameter = 0.00003 * 1. / Acts::UnitConstants::mm;
  float compatSeedWeight      = 200.;
  float impactWeightFactor    = 1.;
  float zOriginWeightFactor   = 1.;
  unsigned int maxSeedsPerSpM = 0;
  std::size_t compatSeedLimit = 2;
  float seedWeightIncrement   = 0;

  /// Enable quality seed confirmation
  bool seedConfirmation = false;

  ///////////////////////////////////////
  /// CENTRAL SEED FILTER PARAMETERS
  float zMinSeedConfCentral            = -250. * Acts::UnitConstants::mm;
  float zMaxSeedConfCentral            = 250. * Acts::UnitConstants::mm;
  float rMaxSeedConfCentral            = 140. * Acts::UnitConstants::mm;
  std::size_t nTopForLargeRCentral     = 1;
  std::size_t nTopForSmallRCentral     = 2;
  float seedConfMinBottomRadiusCentral = 60.0 * Acts::UnitConstants::mm;
  float seedConfMaxZOriginCentral      = 150.0 * Acts::UnitConstants::mm;
  float minImpactSeedConfCentral       = 1.0 * Acts::UnitConstants::mm;

  ///////////////////////////////////////
  /// FORWARD / BACKWARD SEED FILTER PARAMETERS
  float zMinSeedConfForward            = -3000. * Acts::UnitConstants::mm;
  float zMaxSeedConfForward            = 3000. * Acts::UnitConstants::mm;
  float rMaxSeedConfForward            = 140. * Acts::UnitConstants::mm;
  std::size_t nTopForLargeRForward     = 1;
  std::size_t nTopForSmallRForward     = 2;
  float seedConfMinBottomRadiusForward = 60.0 * Acts::UnitConstants::mm;
  float seedConfMaxZOriginForward      = 150.0 * Acts::UnitConstants::mm;
  float minImpactSeedConfForward       = 1.0 * Acts::UnitConstants::mm;

  //////////////////////////////////////////////////////////////////////////
  /// PHYSICS / FIELD PARAMETERS

  /// Magnetic field in z (GeV/[e*mm] = T in Acts units)
  /// Magnetic field  Z component (for helix-based cuts) [Acts units]
  float bFieldInZ = 1.7 * Acts::UnitConstants::T;
  /// Beam position x offset
  float beamPosX = 0.;
  /// Beam position y offset
  float beamPosY = 0.;

  //////////////////////////////////////////////////////////////////////////
  /// TRACK PARAMETER ESTIMATION COVARIANCE

  float locaError   = 1.225 * Acts::UnitConstants::mm;
  float locbError   = 1.225 * Acts::UnitConstants::mm;
  float phiError    = 0.1414 * Acts::UnitConstants::rad;
  float thetaError  = 0.0447 * Acts::UnitConstants::rad;
  float qOverPError = 1. / (6.325 * Acts::UnitConstants::GeV);
  float timeError   = 2 * Acts::UnitConstants::us;
};

inline std::istream& operator>>(std::istream& in,
                                TrackSeedingConfig::SeedingMethod& seedingMethod) {
  std::string s;
  in >> s;
  if (s == "auto") {
    seedingMethod = TrackSeedingConfig::SeedingMethod::Auto;
  } else if (s == "seeding2") {
    seedingMethod = TrackSeedingConfig::SeedingMethod::Seeding2;
  } else if (s == "orthogonal") {
    seedingMethod = TrackSeedingConfig::SeedingMethod::Orthogonal;
  } else {
    in.setstate(std::ios::failbit); // Set the fail bit if the input is not valid
  }
  return in;
}

inline std::ostream& operator<<(std::ostream& out,
                                const TrackSeedingConfig::SeedingMethod& seedingMethod) {
  switch (seedingMethod) {
  case TrackSeedingConfig::SeedingMethod::Auto:
    out << "auto";
    break;
  case TrackSeedingConfig::SeedingMethod::Seeding2:
    out << "seeding2";
    break;
  case TrackSeedingConfig::SeedingMethod::Orthogonal:
    out << "orthogonal";
    break;
  default:
    out.setstate(std::ios::failbit);
  }
  return out;
}

} // namespace eicrecon
