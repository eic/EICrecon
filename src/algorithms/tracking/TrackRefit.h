// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#pragma once

#include <Acts/Definitions/TrackParametrization.hpp>
#include <Acts/EventData/ParticleHypothesis.hpp>
#include <Acts/EventData/SourceLink.hpp>
#if Acts_VERSION_MAJOR >= 46
#include <Acts/EventData/BoundTrackParameters.hpp>
#else
#include <Acts/EventData/TrackParameters.hpp>
#endif
#include <Acts/EventData/VectorMultiTrajectory.hpp>
#include <Acts/EventData/VectorTrackContainer.hpp>
#include <Acts/Geometry/GeometryContext.hpp>
#include <Acts/Geometry/TrackingGeometry.hpp>
#include <Acts/MagneticField/MagneticFieldContext.hpp>
#include <Acts/MagneticField/MagneticFieldProvider.hpp>
#include <Acts/Propagator/PropagatorOptions.hpp>
#include <Acts/Surfaces/Surface.hpp>
#include <Acts/Utilities/CalibrationContext.hpp>
#include <Acts/Utilities/Logger.hpp>
#include <Acts/Utilities/Result.hpp>
#include <ActsExamples/EventData/Track.hpp>
#include <algorithms/algorithm.h>
#include <edm4eic/MCRecoTrackParticleLinkCollection.h>
#include <edm4eic/Measurement2DCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4eic/TrackCollection.h>
#include <Eigen/Core>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "EDM4eicMeasurementCalibrator.h"
#include "TrackRefitConfig.h"
#include "algorithms/interfaces/ActsSvc.h"
#include "algorithms/interfaces/WithPodConfig.h"
#include "algorithms/tracking/ActsGeometryProvider.h"

namespace eicrecon {

using TrackRefitAlgorithm = algorithms::Algorithm<
    algorithms::Input<edm4eic::Measurement2DCollection, Acts::ConstVectorMultiTrajectory,
                      Acts::ConstVectorTrackContainer, std::optional<edm4eic::TrackCollection>,
                      std::optional<edm4eic::ReconstructedParticleCollection>,
                      std::optional<edm4eic::MCRecoTrackParticleLinkCollection>>,
    algorithms::Output<Acts::ConstVectorMultiTrajectory*, Acts::ConstVectorTrackContainer*>>;

/// Refit of existing tracks on their hit assignment, with a new particle hypothesis per track.
///
/// The measurements of each input track (its measurement states, in order; outliers and holes
/// are left out) are refitted from the track's fitted parameters at its reference surface, with
/// the particle hypothesis replaced and the covariance inflated. Because the hits do not
/// change, differences to the input come only from the hypothesis: multiple scattering, mean
/// energy loss and the time of flight all depend on the mass. Electron hypotheses can use the
/// Gaussian-sum filter (GSF), all others use the Kalman filter (KF), followed by the smoother
/// and the extrapolation to the reference surface, as in CKFTracking.
///
/// The hypothesis of a track comes from, in this order: the truth link (only with
/// useTruthPID), the reconstructed particle that uses the track, defaultPdg, and finally the
/// hypothesis of the input track. Truth links and reconstructed particles refer to tracks in
/// inputTracks, which must be the edm4eic::Track collection made from the input Acts tracks
/// (ActsToTracks keeps the order, so track i of the collection is Acts track i).
///
/// The output is in the order of the input. A track whose refit fails is kept unchanged or
/// dropped (dropFailedTracks).
class TrackRefit : public TrackRefitAlgorithm, public WithPodConfig<TrackRefitConfig> {
public:
  using TrackContainer = ActsExamples::TrackContainer;
  using TrackProxy     = TrackContainer::TrackProxy;
  using FitResult      = Acts::Result<TrackProxy>;

  /// Options shared by the fitters
  struct FitterOptions {
    std::reference_wrapper<const Acts::GeometryContext> geoContext;
    std::reference_wrapper<const Acts::MagneticFieldContext> magFieldContext;
    std::reference_wrapper<const Acts::CalibrationContext> calibrationContext;
    /// Surface of the final track parameters (the GSF ends its backward pass there; the KF
    /// result is extrapolated there by the caller, after the hypothesis is set on the track)
    const Acts::Surface* referenceSurface = nullptr;
    Acts::PropagatorPlainOptions propagatorPlainOptions;
  };

  /// Fit function. The fitter templates are instantiated in separate translation units
  /// (TrackRefitKalmanFunction.cc and TrackRefitGsfFunction.cc) to keep compilation units small.
  class TrackFitterFunction {
  public:
    virtual ~TrackFitterFunction() = default;

    virtual FitResult operator()(const std::vector<Acts::SourceLink>& sourceLinks,
                                 const Acts::BoundTrackParameters& initialParameters,
                                 const FitterOptions& options,
                                 const EDM4eicMeasurementCalibrator& calibrator,
                                 TrackContainer& tracks) const = 0;
  };

  static std::shared_ptr<TrackFitterFunction>
  makeKalmanFitterFunction(std::shared_ptr<const Acts::TrackingGeometry> trackingGeometry,
                           std::shared_ptr<const Acts::MagneticFieldProvider> magneticField,
                           const Acts::Logger& logger);

  /// Merge method of the GSF mixture into the track parameters
  enum class GsfMergeMethod {
    kMaxWeight,          ///< mode, mixture covariance (Acts eMaxWeight)
    kMean,               ///< mixture mean and covariance (Acts eMean)
    kMaxWeightComponent, ///< mode and covariance of the component with the largest weight
  };

  static std::shared_ptr<TrackFitterFunction>
  makeGsfFitterFunction(std::shared_ptr<const Acts::TrackingGeometry> trackingGeometry,
                        std::shared_ptr<const Acts::MagneticFieldProvider> magneticField,
                        std::size_t maxComponents, double weightCutoff, GsfMergeMethod mergeMethod,
                        const Acts::Logger& logger);

  TrackRefit(std::string_view name)
      : TrackRefitAlgorithm{name,
                            {"inputMeasurements", "inputActsTrackStates", "inputActsTracks",
                             "inputTracks", "inputReconstructedParticles", "inputTrackLinks"},
                            {"outputActsTrackStates", "outputActsTracks"},
                            "Refit tracks on their hits with a new particle hypothesis"} {}

  void init() final;
  void process(const Input&, const Output&) const final;

  // --- Helpers, public for testing ---

  /// PDG code of the hypothesis: the first nonzero of truth, reconstructed, default and input
  /// PDG, as an absolute value (the charge sign is in q/p). 0 if all are 0.
  static int resolveHypothesisPdg(int truthPdg, int recoPdg, int defaultPdg, int inputPdg);

  /// Acts particle hypothesis for a PDG code (sign ignored), or nullopt for codes that Acts does
  /// not know and for neutral particles, which cannot be fitted
  static std::optional<Acts::ParticleHypothesis> particleHypothesisFromPdg(int pdg);

  /// Starting covariance: input covariance with the [loc0, loc1, phi, theta, q/p] block scaled
  /// by factor, keeping the correlation coefficients (cov -> D cov D with D diagonal). With a
  /// timeVariance, the time is uncorrelated with that variance; without, the time variance is
  /// kept as is.
  static Acts::BoundMatrix startCovariance(const Acts::BoundMatrix& cov, double factor,
                                           std::optional<double> timeVariance);

  /// What to do with one input track
  enum class TrackAction {
    kRefit,     ///< refit with the new hypothesis
    kCopyInput, ///< copy the input track unchanged
    kDrop,      ///< leave the track out of the output
  };

  /// Action before the fit: copy if the hypothesis is not changed and those tracks are skipped
  static TrackAction actionBeforeFit(bool hypothesisChanged, bool skipUnchangedHypothesis);

  /// Action after a failed fit, under the failure policy
  static TrackAction actionAfterFailedFit(bool dropFailedTracks);

  /// Uncalibrated source links of the measurement states of a track (not outliers, holes or
  /// material states), in the order of the track from first to last state
  template <typename track_proxy_t>
  static std::vector<Acts::SourceLink> measurementSourceLinks(const track_proxy_t& track) {
    std::vector<Acts::SourceLink> sourceLinks;
    for (const auto& state : track.trackStatesReversed()) {
      // isMeasurement: has a measurement that is not an outlier
      if (state.typeFlags().isMeasurement() && state.hasUncalibratedSourceLink()) {
        sourceLinks.push_back(state.getUncalibratedSourceLink());
      }
    }
    std::reverse(sourceLinks.begin(), sourceLinks.end());
    return sourceLinks;
  }

private:
  /// Hypothesis PDG per input track from the truth links and from the reconstructed particles,
  /// 0 where they give none
  struct PidPdgs {
    std::vector<int> truth;
    std::vector<int> reco;
  };
  PidPdgs pidPdgPerTrack(std::size_t nTracks, const edm4eic::TrackCollection* tracks,
                         const edm4eic::ReconstructedParticleCollection* particles,
                         const edm4eic::MCRecoTrackParticleLinkCollection* links) const;

  std::shared_ptr<const Acts::Logger> m_acts_logger{nullptr};
  std::shared_ptr<TrackFitterFunction> m_kfFunction;
  std::shared_ptr<TrackFitterFunction> m_gsfFunction;
  bool m_useGsfForElectrons = true;

  std::shared_ptr<const ActsGeometryProvider> m_geoSvc{
      algorithms::ActsSvc::instance().acts_geometry_provider()};

  /// DD4hep system IDs of the detectors whose measurements include time
  std::set<std::uint8_t> m_timeSystemIDs;

  const Acts::Logger& acts_logger() const { return *m_acts_logger; }
};

} // namespace eicrecon
