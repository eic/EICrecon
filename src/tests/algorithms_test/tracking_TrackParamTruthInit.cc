// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#include <Acts/Definitions/Algebra.hpp>
#include <Acts/Definitions/TrackParametrization.hpp>
#include <Acts/Definitions/Units.hpp>
#include <Acts/EventData/TrackStatePropMask.hpp>
#include <Acts/EventData/Types.hpp>
#include <Acts/EventData/VectorMultiTrajectory.hpp>
#include <Acts/Geometry/GeometryContext.hpp>
#include <Acts/TrackFitting/GainMatrixSmoother.hpp>
#include <Acts/TrackFitting/GainMatrixUpdater.hpp>
#include <Acts/Utilities/Result.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <edm4eic/Cov6f.h>
#include <edm4eic/EDM4eicVersion.h>
#include <edm4eic/TrackParametersCollection.h>
#include <edm4eic/TrackSeedCollection.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/EventHeaderCollection.h>
#include <edm4hep/MCParticleCollection.h>
#include <edm4hep/Vector3d.h>
#include <Eigen/Core>
#include <Eigen/Eigenvalues>
#include <Eigen/Householder>
#include <Eigen/Jacobi>
#include <any>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

#include "algorithms/tracking/TrackParamTruthInit.h"
#include "algorithms/tracking/TrackParamTruthInitConfig.h"
#include "extensions/edm4eic/EDM4eicToActs.h"

namespace {

/// Covariance, in Acts units, of the seed of a 1 GeV pion at 0.3 rad
Acts::BoundMatrix seedCovariance(const TrackParamTruthInitConfig& cfg) {
  edm4hep::EventHeaderCollection headers;
  headers.create();
  edm4hep::MCParticleCollection particles;
  auto particle = particles.create();
  particle.setPDG(211);
  particle.setSimulatorStatus(1);
  particle.setMomentum(edm4hep::Vector3d{std::sin(0.3), 0., std::cos(0.3)});

  eicrecon::TrackParamTruthInit algo("TrackParamTruthInit");
  algo.applyConfig(cfg);
  algo.init();
  auto seeds      = std::make_unique<edm4eic::TrackSeedCollection>();
  auto parameters = std::make_unique<edm4eic::TrackParametersCollection>();
  algo.process({&headers, &particles}, {seeds.get(), parameters.get()});
  REQUIRE(parameters->size() == 1);

  const auto seed_cov   = (*parameters)[0].getCovariance();
  Acts::BoundMatrix cov = Acts::BoundMatrix::Zero();
  for (std::size_t i = 0; const auto& [a, x] : eicrecon::edm4eic_indexed_units) {
    for (std::size_t j = 0; const auto& [b, y] : eicrecon::edm4eic_indexed_units) {
      cov(a, b) = seed_cov(i, j) * x * y;
      ++j;
    }
    ++i;
  }
  return cov;
}

/// Covariance at the first of eight layers, after filtering and smoothing with the Acts Kalman
/// classes used by CKFTracking. The last two layers measure time.
Acts::BoundMatrix smoothedCovariance(const Acts::BoundMatrix& seed_cov) {
  using enum Acts::TrackStatePropMask;
  constexpr double layer_distance = 200. * Acts::UnitConstants::mm;
  constexpr double theta          = 0.3;
  constexpr double momentum       = 1. * Acts::UnitConstants::GeV;
  constexpr double mass           = 0.13957 * Acts::UnitConstants::GeV;
  const double energy             = std::hypot(momentum, mass);
  const double path               = layer_distance / std::cos(theta);
  const double curvature          = 0.3 * 1.7e-3; // 1/mm for 1 GeV in 1.7 T

  // Linear transport between layers: time depends on theta and q/p through the path length and
  // the velocity
  Acts::BoundMatrix jacobian                     = Acts::BoundMatrix::Identity();
  jacobian(Acts::eBoundLoc0, Acts::eBoundPhi)    = path * std::sin(theta);
  jacobian(Acts::eBoundLoc0, Acts::eBoundQOverP) = -curvature * path * path / 2 * std::sin(theta);
  jacobian(Acts::eBoundLoc1, Acts::eBoundTheta)  = path / std::cos(theta);
  jacobian(Acts::eBoundPhi, Acts::eBoundQOverP)  = -curvature * path;
  jacobian(Acts::eBoundTime, Acts::eBoundTheta)  = path * std::tan(theta) * energy / momentum;
  jacobian(Acts::eBoundTime, Acts::eBoundQOverP) = path * mass * mass / energy;

  const Acts::GeometryContext gctx = Acts::GeometryContext::dangerouslyDefaultConstruct();
  Acts::BoundVector parameters     = Acts::BoundVector::Zero();
  parameters(Acts::eBoundTheta)    = theta;
  parameters(Acts::eBoundQOverP)   = 1. / momentum;

  const Acts::GainMatrixUpdater updater;
  const Acts::GainMatrixSmoother smoother;
  Acts::VectorMultiTrajectory trajectory;
  auto tip              = Acts::kTrackIndexInvalid;
  Acts::BoundMatrix cov = seed_cov;
  for (std::size_t layer = 0; layer < 8; ++layer) {
    auto state       = trajectory.makeTrackState(Predicted | Filtered | Jacobian | Calibrated, tip);
    tip              = state.index();
    state.jacobian() = jacobian;
    state.predicted()           = parameters;
    state.predictedCovariance() = jacobian * cov * jacobian.transpose();

    if (layer < 6) {
      const double var = std::pow(6. * Acts::UnitConstants::um, 2);
      state.allocateCalibrated(Acts::Vector2(Acts::Vector2::Zero()),
                               Acts::SquareMatrix2(Acts::Vector2(var, var).asDiagonal()));
      state.setProjectorSubspaceIndices(
          std::array<std::uint8_t, 2>{Acts::eBoundLoc0, Acts::eBoundLoc1});
    } else {
      const double var   = std::pow(150. * Acts::UnitConstants::um, 2);
      const double var_t = std::pow(0.025 * Acts::UnitConstants::ns, 2);
      state.allocateCalibrated(Acts::Vector3(Acts::Vector3::Zero()),
                               Acts::SquareMatrix3(Acts::Vector3(var, var, var_t).asDiagonal()));
      state.setProjectorSubspaceIndices(
          std::array<std::uint8_t, 3>{Acts::eBoundLoc0, Acts::eBoundLoc1, Acts::eBoundTime});
    }
    REQUIRE(updater.operator()<Acts::VectorMultiTrajectory>(gctx, state).ok());
    cov = state.filteredCovariance();
  }
  REQUIRE(smoother(gctx, trajectory, tip).ok());

  Acts::BoundMatrix smoothed;
  trajectory.applyBackwards(tip, [&](const auto& state) { smoothed = state.smoothedCovariance(); });
  return smoothed;
}

/// Smallest eigenvalue of the correlation matrix, negative if the covariance is indefinite
double smallestEigenvalue(const Acts::BoundMatrix& cov) {
  const Acts::BoundVector scale       = cov.diagonal().cwiseAbs().cwiseSqrt().cwiseInverse();
  const Acts::BoundMatrix correlation = scale.asDiagonal() * cov * scale.asDiagonal();
  return Eigen::SelfAdjointEigenSolver<Acts::BoundMatrix>(correlation, Eigen::EigenvaluesOnly)
      .eigenvalues()
      .minCoeff();
}

} // namespace

TEST_CASE("TrackParamTruthInit sets the seed covariance from the configuration",
          "[TrackParamTruthInit]") {
  TrackParamTruthInitConfig cfg;
  cfg.locaError = 2. * edm4eic::unit::mm;
  cfg.locbError = 3. * edm4eic::unit::mm;
#if EDM4EIC_BUILD_VERSION > EDM4EIC_VERSION(8, 11, 0)
  cfg.phiError   = 0.04 * edm4eic::unit::rad;
  cfg.thetaError = 0.05 * edm4eic::unit::rad;
#else // edm4eic::unit::rad is not available
  cfg.phiError   = 0.04; // rad
  cfg.thetaError = 0.05; // rad
#endif
  cfg.qOverPError = 0.06 / edm4eic::unit::GeV;
  cfg.timeError   = 70. * edm4eic::unit::ns;

  Acts::BoundVector expected;
  expected(Acts::eBoundLoc0)   = 2. * Acts::UnitConstants::mm;
  expected(Acts::eBoundLoc1)   = 3. * Acts::UnitConstants::mm;
  expected(Acts::eBoundPhi)    = 0.04 * Acts::UnitConstants::rad;
  expected(Acts::eBoundTheta)  = 0.05 * Acts::UnitConstants::rad;
  expected(Acts::eBoundQOverP) = 0.06 / Acts::UnitConstants::GeV;
  expected(Acts::eBoundTime)   = 70. * Acts::UnitConstants::ns;

  const auto cov = seedCovariance(cfg);
  for (std::size_t i = 0; i < Acts::eBoundSize; ++i) {
    for (std::size_t j = 0; j < Acts::eBoundSize; ++j) {
      CAPTURE(i, j);
      CHECK(cov(i, j) == Catch::Approx(i == j ? expected(i) * expected(i) : 0.));
    }
  }
}

TEST_CASE("TrackParamTruthInit seeds keep the covariance of time tracks positive definite",
          "[TrackParamTruthInit]") {
  const auto smoothed = smoothedCovariance(seedCovariance(TrackParamTruthInitConfig{}));
  CHECK(smoothed(Acts::eBoundTime, Acts::eBoundTime) > 0.);
  CHECK(smallestEigenvalue(smoothed) > 0.);
}
