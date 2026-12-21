// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2022 - 2026 Whitney Armstrong, Wouter Deconinck, Dmitry Romanov, Shujie Li, Dmitry Kalinkin

#pragma once

#include <Acts/Definitions/Algebra.hpp>
#include <Acts/Definitions/TrackParametrization.hpp>
#include <Acts/Definitions/Units.hpp>
#include <Acts/EventData/SourceLink.hpp>
#include <Acts/EventData/VectorMultiTrajectory.hpp>
#include <Acts/Geometry/GeometryContext.hpp>
#include <Acts/Geometry/GeometryIdentifier.hpp>
#include <Acts/Utilities/CalibrationContext.hpp>
#include <ActsExamples/EventData/IndexSourceLink.hpp>
#include <edm4eic/Cov3f.h>
#include <edm4eic/Measurement2DCollection.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/Vector2f.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>

namespace eicrecon {

/// Whether a measurement is calibrated with time, based on the DD4hep system ID stored in the
/// extra field of the geometry identifier of its surface
inline bool measurementUsesTime(const edm4eic::Measurement2D& meas2D,
                                const std::set<std::uint8_t>& timeSystemIDs) {
  return timeSystemIDs.contains(Acts::GeometryIdentifier{meas2D.getSurface()}.extra());
}

/// Index of the first measurement that is calibrated with time but has no valid (finite,
/// positive) time variance, or nullopt if there is none. Time-enabled calibration requires a
/// valid time variance on every measurement that uses it.
inline std::optional<std::size_t>
findInvalidTimeMeasurement(const edm4eic::Measurement2DCollection& meas2Ds,
                           const std::set<std::uint8_t>& timeSystemIDs) {
  if (timeSystemIDs.empty()) {
    return std::nullopt;
  }
  for (std::size_t index = 0; index < meas2Ds.size(); ++index) {
    const auto& meas2D = meas2Ds[index];
    if (!measurementUsesTime(meas2D, timeSystemIDs)) {
      continue;
    }
    const float var_t = meas2D.getCovariance().zz;
    if (!std::isfinite(var_t) || var_t <= 0) {
      return index;
    }
  }
  return std::nullopt;
}

/// Calibrator for ActsExamples::IndexSourceLink source links that index into an
/// edm4eic::Measurement2DCollection.
///
/// Measurements on surfaces of the detectors in timeSystemIDs are calibrated with
/// (loc0, loc1, time), all others with (loc0, loc1). Used by track finding (CKFTracking)
/// and track fitting (TrackRefit) so that both see the same calibrated measurements.
class EDM4eicMeasurementCalibrator {
public:
  EDM4eicMeasurementCalibrator(const edm4eic::Measurement2DCollection* meas2Ds,
                               const std::set<std::uint8_t>& timeSystemIDs)
      : m_meas2Ds(meas2Ds), m_timeSystemIDs(&timeSystemIDs) {}

  void calibrate(const Acts::GeometryContext& /*gctx*/, const Acts::CalibrationContext& /*cctx*/,
                 const Acts::SourceLink& sourceLink,
                 Acts::VectorMultiTrajectory::TrackStateProxy trackState) const {
    trackState.setUncalibratedSourceLink(Acts::SourceLink{sourceLink});
    const auto& idxSourceLink = sourceLink.get<ActsExamples::IndexSourceLink>();
    const auto& meas2D        = (*m_meas2Ds)[idxSourceLink.index()];

    if (measurementUsesTime(meas2D, *m_timeSystemIDs)) {
      calibrateImpl<3>(meas2D, trackState);
    } else {
      calibrateImpl<2>(meas2D, trackState);
    }
  }

private:
  /// Fill the calibrated measurement with loc0, loc1 (N = 2) and additionally time (N = 3)
  template <std::size_t N>
  static void calibrateImpl(const edm4eic::Measurement2D& meas2D,
                            Acts::VectorMultiTrajectory::TrackStateProxy& trackState) {
    Acts::Vector<N> loc       = Acts::Vector<N>::Zero();
    Acts::SquareMatrix<N> cov = Acts::SquareMatrix<N>::Zero();
    // Bound parameters that make up the calibrated measurement, in storage order
    constexpr auto indices = []() {
      std::array<std::uint8_t, N> idx{static_cast<std::uint8_t>(Acts::eBoundLoc0),
                                      static_cast<std::uint8_t>(Acts::eBoundLoc1)};
      if constexpr (N == 3) {
        idx[2] = static_cast<std::uint8_t>(Acts::eBoundTime);
      }
      return idx;
    }();
    // Position of a bound parameter within the compact calibrated vector
    constexpr auto position = [indices](Acts::BoundIndices bound) {
      return static_cast<std::size_t>(std::find(indices.begin(), indices.end(), bound) -
                                      indices.begin());
    };
    constexpr std::size_t iLoc0 = position(Acts::eBoundLoc0);
    constexpr std::size_t iLoc1 = position(Acts::eBoundLoc1);

    constexpr auto mm  = Acts::UnitConstants::mm / edm4eic::unit::mm;
    constexpr auto mm2 = mm * mm;
    loc[iLoc0]         = meas2D.getLoc().a * mm;
    loc[iLoc1]         = meas2D.getLoc().b * mm;
    cov(iLoc0, iLoc0)  = meas2D.getCovariance().xx * mm2;
    cov(iLoc1, iLoc1)  = meas2D.getCovariance().yy * mm2;
    cov(iLoc0, iLoc1)  = meas2D.getCovariance().xy * mm2;
    cov(iLoc1, iLoc0)  = meas2D.getCovariance().xy * mm2;

    if constexpr (N == 3) {
      constexpr std::size_t iTime = position(Acts::eBoundTime);
      constexpr auto ns           = Acts::UnitConstants::ns / edm4eic::unit::ns;
      constexpr auto ns2          = ns * ns;
      // The time variance is stored in the zz component of the measurement covariance
      loc[iTime]        = meas2D.getTime() * ns;
      cov(iTime, iTime) = meas2D.getCovariance().zz * ns2;
      cov(iLoc0, iTime) = meas2D.getCovariance().xz * mm * ns;
      cov(iTime, iLoc0) = cov(iLoc0, iTime);
      cov(iLoc1, iTime) = meas2D.getCovariance().yz * mm * ns;
      cov(iTime, iLoc1) = cov(iLoc1, iTime);
    }

    trackState.allocateCalibrated(loc, cov);
    trackState.setProjectorSubspaceIndices(indices);
  }

  const edm4eic::Measurement2DCollection* m_meas2Ds;
  const std::set<std::uint8_t>* m_timeSystemIDs;
};

} // namespace eicrecon
