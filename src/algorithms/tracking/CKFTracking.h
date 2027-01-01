// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2022 Whitney Armstrong, Wouter Deconinck

#pragma once

#include <Acts/EventData/ParticleHypothesis.hpp>
#include <Acts/EventData/VectorMultiTrajectory.hpp>
#include <Acts/EventData/VectorTrackContainer.hpp>
#include <Acts/Geometry/TrackingGeometry.hpp>
#include <Acts/MagneticField/MagneticFieldProvider.hpp>
#include <Acts/TrackFinding/CombinatorialKalmanFilter.hpp>
#include <Acts/TrackFinding/MeasurementSelector.hpp>
#include <Acts/Utilities/Logger.hpp>
#include <Acts/Utilities/Result.hpp>
#include <ActsExamples/EventData/Track.hpp>
#include <algorithms/algorithm.h>
#include <edm4eic/Measurement2DCollection.h>
#include <edm4eic/TrackSeedCollection.h>
#include <Eigen/Core>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "algorithms/interfaces/ActsSvc.h"
#include "algorithms/interfaces/WithPodConfig.h"
#include "algorithms/tracking/ActsDD4hepDetector.h"
#include "algorithms/tracking/CKFTrackingConfig.h"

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

using CKFTrackingAlgorithm = algorithms::Algorithm<
    algorithms::Input<edm4eic::TrackSeedCollection, edm4eic::Measurement2DCollection>,
    algorithms::Output<Acts::ConstVectorMultiTrajectory*, Acts::ConstVectorTrackContainer*>>;

/** Fitting algorithm implementation .
 *
 * \ingroup tracking
 */

class CKFTracking : public CKFTrackingAlgorithm, public WithPodConfig<eicrecon::CKFTrackingConfig> {
public:
  /// Track finder function that takes input measurements, initial trackstate
  /// and track finder options and returns some track-finder-specific result.
  using TrackFinderOptions = Acts::CombinatorialKalmanFilterOptions<ActsExamples::TrackContainer>;
  using TrackFinderResult  = Acts::Result<std::vector<ActsExamples::TrackContainer::TrackProxy>>;

  /// Find function that takes the above parameters
  /// @note This is separated into a virtual interface to keep compilation units
  /// small
  class CKFTrackingFunction {
  public:
    virtual ~CKFTrackingFunction() = default;

    virtual TrackFinderResult operator()(const ActsExamples::TrackParameters&,
                                         const TrackFinderOptions&,
                                         ActsExamples::TrackContainer&) const = 0;
  };

  /// Create the track finder function implementation.
  /// The magnetic field is intentionally given by-value since the variantresults
  /// contains shared_ptr anyways.
  static std::shared_ptr<CKFTrackingFunction>
  makeCKFTrackingFunction(std::shared_ptr<const Acts::TrackingGeometry> trackingGeometry,
                          std::shared_ptr<const Acts::MagneticFieldProvider> magneticField,
                          const Acts::Logger& logger);

  CKFTracking(std::string_view name)
      : CKFTrackingAlgorithm{name,
                             {"inputTrackParameters", "inputMeasurements"},
                             {"outputActsTrackStates", "outputActsTracks"},
                             "Combinatorial Kalman Filter track finding"} {}

  void init() final;
  void process(const Input&, const Output&) const final;

private:
  const algorithms::ActsSvc& m_actsSvc{algorithms::ActsSvc::instance()};
  std::shared_ptr<const Acts::Logger> m_acts_logger{nullptr};
  std::shared_ptr<CKFTrackingFunction> m_trackFinderFunc;
  std::shared_ptr<const eicrecon::ActsDD4hepDetector> m_acts_detector{};
  std::shared_ptr<const Acts::MagneticFieldProvider> m_BField{};

  std::optional<Acts::MeasurementSelector> m_measurementSelector;

  /// Particle hypothesis assigned to the initial track parameters
  std::optional<Acts::ParticleHypothesis> m_particleHypothesis;

  /// DD4hep system IDs of the detectors whose measurements include time
  std::set<std::uint8_t> m_timeSystemIDs;

  /// Private access to the logging instance
  const Acts::Logger& acts_logger() const { return *m_acts_logger; }
};

} // namespace eicrecon
