// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#include <Acts/Definitions/PdgParticle.hpp>
#include <Acts/Definitions/TrackParametrization.hpp>
#include <Acts/Definitions/Units.hpp>
#include <Acts/EventData/ParticleHypothesis.hpp>
#include <Acts/EventData/SourceLink.hpp>
#include <Acts/EventData/TrackStatePropMask.hpp>
#include <Acts/EventData/VectorMultiTrajectory.hpp>
#include <Acts/EventData/VectorTrackContainer.hpp>
#include <Acts/Geometry/GeometryContext.hpp>
#include <Acts/Geometry/GeometryIdentifier.hpp>
#include <Acts/Utilities/CalibrationContext.hpp>
#include <ActsExamples/EventData/IndexSourceLink.hpp>
#include <ActsExamples/EventData/Track.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <edm4eic/Cov3f.h>
#include <edm4eic/Measurement2DCollection.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/Vector2f.h>
#include <Eigen/Core>
#include <any>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <vector>

#include "algorithms/tracking/EDM4eicMeasurementCalibrator.h"
#include "algorithms/tracking/TrackRefit.h"

using eicrecon::TrackRefit;

TEST_CASE("TrackRefit hypothesis PDG: truth, reconstructed, default, input", "[TrackRefit]") {
  // First nonzero wins
  CHECK(TrackRefit::resolveHypothesisPdg(321, 2212, 11, 211) == 321);
  CHECK(TrackRefit::resolveHypothesisPdg(0, 2212, 11, 211) == 2212);
  CHECK(TrackRefit::resolveHypothesisPdg(0, 0, 11, 211) == 11);
  // Fallback: the input track's own hypothesis
  CHECK(TrackRefit::resolveHypothesisPdg(0, 0, 0, 211) == 211);
  CHECK(TrackRefit::resolveHypothesisPdg(0, 0, 0, 0) == 0);
  // The sign is dropped: the charge sign is in q/p
  CHECK(TrackRefit::resolveHypothesisPdg(-321, 0, 0, 211) == 321);
  CHECK(TrackRefit::resolveHypothesisPdg(0, -11, 0, 211) == 11);
}

TEST_CASE("TrackRefit particle hypothesis from PDG", "[TrackRefit]") {
  using Acts::UnitConstants::GeV;

  const auto pion = TrackRefit::particleHypothesisFromPdg(-211);
  REQUIRE(pion.has_value());
  CHECK(pion->absolutePdg() == Acts::PdgParticle::ePionPlus);
  CHECK(pion->mass() / GeV == Catch::Approx(0.13957).epsilon(1e-3));
  CHECK(pion->absoluteCharge() == Catch::Approx(1.));

  const auto kaon = TrackRefit::particleHypothesisFromPdg(321);
  REQUIRE(kaon.has_value());
  CHECK(kaon->mass() / GeV == Catch::Approx(0.493677).epsilon(1e-3));

  const auto proton = TrackRefit::particleHypothesisFromPdg(-2212);
  REQUIRE(proton.has_value());
  CHECK(proton->absolutePdg() == Acts::PdgParticle::eProton);
  CHECK(proton->mass() / GeV == Catch::Approx(0.938272).epsilon(1e-3));

  const auto electron = TrackRefit::particleHypothesisFromPdg(11);
  REQUIRE(electron.has_value());
  CHECK(electron->absolutePdg() == Acts::PdgParticle::eElectron);

  // Not fittable: no PDG, neutral particles, unknown codes
  CHECK_FALSE(TrackRefit::particleHypothesisFromPdg(0).has_value());
  CHECK_FALSE(TrackRefit::particleHypothesisFromPdg(22).has_value());
  CHECK_FALSE(TrackRefit::particleHypothesisFromPdg(2112).has_value());
  CHECK_FALSE(TrackRefit::particleHypothesisFromPdg(999999).has_value());
}

TEST_CASE("TrackRefit start covariance", "[TrackRefit]") {
  Acts::BoundMatrix cov                     = Acts::BoundMatrix::Identity();
  cov(Acts::eBoundLoc0, Acts::eBoundPhi)    = 0.5;
  cov(Acts::eBoundPhi, Acts::eBoundLoc0)    = 0.5;
  cov(Acts::eBoundQOverP, Acts::eBoundTime) = 0.25;
  cov(Acts::eBoundTime, Acts::eBoundQOverP) = 0.25;

  SECTION("keep time: spatial block inflated, correlations kept") {
    const auto start = TrackRefit::startCovariance(cov, 100., std::nullopt);
    CHECK(start(Acts::eBoundLoc0, Acts::eBoundLoc0) == Catch::Approx(100.));
    CHECK(start(Acts::eBoundQOverP, Acts::eBoundQOverP) == Catch::Approx(100.));
    CHECK(start(Acts::eBoundLoc0, Acts::eBoundPhi) == Catch::Approx(50.));
    CHECK(start(Acts::eBoundTime, Acts::eBoundTime) == Catch::Approx(1.));
    // Correlation coefficient of q/p and time is unchanged
    const double rho = start(Acts::eBoundQOverP, Acts::eBoundTime) /
                       std::sqrt(start(Acts::eBoundQOverP, Acts::eBoundQOverP) *
                                 start(Acts::eBoundTime, Acts::eBoundTime));
    CHECK(rho == Catch::Approx(0.25));
    CHECK(start.isApprox(start.transpose()));
  }

  SECTION("time prior replaces time row and column") {
    const auto start = TrackRefit::startCovariance(cov, 100., 4.e6);
    CHECK(start(Acts::eBoundTime, Acts::eBoundTime) == Catch::Approx(4.e6));
    CHECK(start(Acts::eBoundQOverP, Acts::eBoundTime) == 0.);
    CHECK(start(Acts::eBoundTime, Acts::eBoundQOverP) == 0.);
    CHECK(start(Acts::eBoundQOverP, Acts::eBoundQOverP) == Catch::Approx(100.));
    CHECK(start(Acts::eBoundLoc0, Acts::eBoundPhi) == Catch::Approx(50.));
  }

  SECTION("factor 1 without time prior is the identity") {
    CHECK(TrackRefit::startCovariance(cov, 1., std::nullopt).isApprox(cov));
  }
}

TEST_CASE("TrackRefit track actions: skip and failure policy", "[TrackRefit]") {
  using Action = TrackRefit::TrackAction;
  CHECK(TrackRefit::actionBeforeFit(true, false) == Action::kRefit);
  CHECK(TrackRefit::actionBeforeFit(true, true) == Action::kRefit);
  CHECK(TrackRefit::actionBeforeFit(false, false) == Action::kRefit);
  CHECK(TrackRefit::actionBeforeFit(false, true) == Action::kCopyInput);
  CHECK(TrackRefit::actionAfterFailedFit(false) == Action::kCopyInput);
  CHECK(TrackRefit::actionAfterFailedFit(true) == Action::kDrop);
}

TEST_CASE("TrackRefit uses the measurement states of a track, in order", "[TrackRefit]") {
  ActsExamples::TrackContainer tracks(std::make_shared<Acts::VectorTrackContainer>(),
                                      std::make_shared<Acts::VectorMultiTrajectory>());
  auto track = tracks.makeTrack();

  // States from first to last: measurement, hole, outlier, material, measurement
  const auto add_state = [&](std::size_t index, auto set_flags, bool with_source_link) {
    auto state = track.appendTrackState(Acts::TrackStatePropMask::None);
    set_flags(state.typeFlags());
    if (with_source_link) {
      const auto geo_id = Acts::GeometryIdentifier().withVolume(1).withSensitive(index + 1);
      state.setUncalibratedSourceLink(Acts::SourceLink{
          ActsExamples::IndexSourceLink{geo_id, static_cast<std::uint32_t>(index)}});
    }
  };
  add_state(0, [](auto flags) { flags.setIsMeasurement(); }, true);
  add_state(1, [](auto flags) { flags.setIsHole(); }, false);
  add_state(2, [](auto flags) { flags.setHasMeasurement().setIsOutlier(); }, true);
  add_state(3, [](auto flags) { flags.setIsMaterial(); }, false);
  add_state(4, [](auto flags) { flags.setIsMeasurement(); }, true);

  const auto source_links = TrackRefit::measurementSourceLinks(track);
  REQUIRE(source_links.size() == 2);
  CHECK(source_links[0].get<ActsExamples::IndexSourceLink>().index() == 0);
  CHECK(source_links[1].get<ActsExamples::IndexSourceLink>().index() == 4);
}

TEST_CASE("EDM4eicMeasurementCalibrator: space and space-time measurements",
          "[TrackRefit][EDM4eicMeasurementCalibrator]") {
  constexpr std::uint8_t time_system = 5;
  const auto geo_id =
      Acts::GeometryIdentifier().withVolume(2).withSensitive(3).withExtra(time_system);

  edm4eic::Measurement2DCollection meas2Ds;
  auto meas2D = meas2Ds.create();
  meas2D.setSurface(geo_id.value());
  meas2D.setLoc({1.5F * edm4eic::unit::mm, -2.F * edm4eic::unit::mm});
  meas2D.setTime(3.F * edm4eic::unit::ns);
  edm4eic::Cov3f cov;
  cov.xx = 0.01F;   // mm^2
  cov.yy = 0.04F;   // mm^2
  cov.xy = 0.001F;  // mm^2
  cov.zz = 0.0025F; // ns^2
  meas2D.setCovariance(cov);

  const auto gctx = Acts::GeometryContext::dangerouslyDefaultConstruct();
  const Acts::CalibrationContext cctx;
  const Acts::SourceLink source_link{ActsExamples::IndexSourceLink{geo_id, 0}};
  Acts::VectorMultiTrajectory trajectory;

  SECTION("without time") {
    const std::set<std::uint8_t> time_systems{};
    CHECK_FALSE(eicrecon::measurementUsesTime(meas2D, time_systems));
    const eicrecon::EDM4eicMeasurementCalibrator calibrator(&meas2Ds, time_systems);
    auto state = trajectory.makeTrackState(Acts::TrackStatePropMask::Calibrated);
    calibrator.calibrate(gctx, cctx, source_link, state);
    REQUIRE(state.calibratedSize() == 2);
    CHECK(state.calibrated<2>()[0] / Acts::UnitConstants::mm == Catch::Approx(1.5));
    CHECK(state.calibrated<2>()[1] / Acts::UnitConstants::mm == Catch::Approx(-2.));
    CHECK(state.calibratedCovariance<2>()(1, 1) /
              (Acts::UnitConstants::mm * Acts::UnitConstants::mm) ==
          Catch::Approx(0.04));
  }

  SECTION("with time") {
    const std::set<std::uint8_t> time_systems{time_system};
    CHECK(eicrecon::measurementUsesTime(meas2D, time_systems));
    const eicrecon::EDM4eicMeasurementCalibrator calibrator(&meas2Ds, time_systems);
    auto state = trajectory.makeTrackState(Acts::TrackStatePropMask::Calibrated);
    calibrator.calibrate(gctx, cctx, source_link, state);
    REQUIRE(state.calibratedSize() == 3);
    // Time in Acts units, where ns is a length
    CHECK(state.calibrated<3>()[2] / Acts::UnitConstants::ns == Catch::Approx(3.));
    CHECK(state.calibratedCovariance<3>()(2, 2) /
              (Acts::UnitConstants::ns * Acts::UnitConstants::ns) ==
          Catch::Approx(0.0025));
    CHECK(state.getUncalibratedSourceLink().get<ActsExamples::IndexSourceLink>().index() == 0);
  }

  SECTION("invalid time variance") {
    const std::set<std::uint8_t> time_systems{time_system};
    CHECK_FALSE(eicrecon::findInvalidTimeMeasurement(meas2Ds, time_systems).has_value());
    cov.zz = 0.F;
    meas2D.setCovariance(cov);
    CHECK(eicrecon::findInvalidTimeMeasurement(meas2Ds, time_systems) == 0);
    // Without time systems, the time variance does not matter
    CHECK_FALSE(eicrecon::findInvalidTimeMeasurement(meas2Ds, {}).has_value());
  }
}
