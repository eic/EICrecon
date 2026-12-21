// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#include <Acts/EventData/BoundTrackParameters.hpp>
#include <Acts/EventData/MultiComponentTrackParameters.hpp>
#include <Acts/EventData/SourceLink.hpp>
#include <Acts/EventData/TrackStatePropMask.hpp>
#include <Acts/EventData/VectorMultiTrajectory.hpp>
#include <Acts/EventData/VectorTrackContainer.hpp>
#include <Acts/Geometry/TrackingGeometry.hpp>
#include <Acts/MagneticField/MagneticFieldProvider.hpp>
#include <Acts/Propagator/MultiEigenStepperLoop.hpp>
#include <Acts/Propagator/Navigator.hpp>
#include <Acts/Propagator/Propagator.hpp>
#include <Acts/TrackFitting/BetheHeitlerApprox.hpp>
#include <Acts/TrackFitting/GainMatrixUpdater.hpp>
#include <Acts/TrackFitting/GaussianSumFitter.hpp>
#include <Acts/TrackFitting/GsfError.hpp>
#include <Acts/TrackFitting/GsfMixtureReduction.hpp>
#include <Acts/TrackFitting/GsfOptions.hpp>
#include <Acts/Utilities/Logger.hpp>
#include <ActsExamples/EventData/IndexSourceLink.hpp>
#include <ActsExamples/EventData/Track.hpp>
#include <algorithm>
#include <cstddef>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "EDM4eicMeasurementCalibrator.h"
#include "TrackRefit.h"

namespace eicrecon {

namespace {

  using MultiStepper = Acts::MultiEigenStepperLoop<>;
  using Navigator    = Acts::Navigator;
  using Propagator   = Acts::Propagator<MultiStepper, Navigator>;
  using Fitter       = Acts::GaussianSumFitter<Propagator, Acts::VectorMultiTrajectory>;

  /// Gaussian-sum filter: energy loss by bremsstrahlung as a Bethe-Heitler mixture, with the
  /// default parameterization that Acts ships in its source code (no data file needed). The
  /// mixture is reduced by the KL distance in q/p. The backward pass ends on the reference
  /// surface, so the result needs no further extrapolation.
  struct GsfFitterFunctionImpl final : public TrackRefit::TrackFitterFunction {
    Fitter fitter;
    std::shared_ptr<const Acts::TrackingGeometry> trackingGeometry;
    Acts::GainMatrixUpdater updater;
    std::size_t maxComponents;
    double weightCutoff;
    TrackRefit::GsfMergeMethod mergeMethod;

    GsfFitterFunctionImpl(Fitter&& f, std::shared_ptr<const Acts::TrackingGeometry> tg,
                          std::size_t maxCmps, double cutoff, TrackRefit::GsfMergeMethod merge)
        : fitter(std::move(f))
        , trackingGeometry(std::move(tg))
        , maxComponents(maxCmps)
        , weightCutoff(cutoff)
        , mergeMethod(merge) {}

    TrackRefit::FitResult operator()(const std::vector<Acts::SourceLink>& sourceLinks,
                                     const Acts::BoundTrackParameters& initialParameters,
                                     const TrackRefit::FitterOptions& options,
                                     const EDM4eicMeasurementCalibrator& calibrator,
                                     TrackRefit::TrackContainer& tracks) const override {
      const ActsExamples::IndexSourceLinkSurfaceAccessor surfaceAccessor{*trackingGeometry};

      Acts::GsfExtensions<Acts::VectorMultiTrajectory> extensions;
      extensions.calibrator.connect<&EDM4eicMeasurementCalibrator::calibrate>(&calibrator);
      extensions.updater.connect<&Acts::GainMatrixUpdater::operator()<Acts::VectorMultiTrajectory>>(
          &updater);
      extensions.surfaceAccessor.connect<&ActsExamples::IndexSourceLinkSurfaceAccessor::operator()>(
          &surfaceAccessor);
      extensions.mixtureReducer.connect<&Acts::reduceMixtureWithKLDistance>();

      Acts::GsfOptions<Acts::VectorMultiTrajectory> gsfOptions(
          options.geoContext, options.magFieldContext, options.calibrationContext);
      gsfOptions.extensions             = extensions;
      gsfOptions.propagatorPlainOptions = options.propagatorPlainOptions;
      gsfOptions.referenceSurface       = options.referenceSurface;
      gsfOptions.maxComponents          = maxComponents;
      gsfOptions.weightCutoff           = weightCutoff;
      gsfOptions.componentMergeMethod   = (mergeMethod == TrackRefit::GsfMergeMethod::kMean)
                                              ? Acts::ComponentMergeMethod::eMean
                                              : Acts::ComponentMergeMethod::eMaxWeight;
      gsfOptions.abortOnError           = false;

      if (mergeMethod != TrackRefit::GsfMergeMethod::kMaxWeightComponent) {
        return fitter.fit(sourceLinks.begin(), sourceLinks.end(), initialParameters, gsfOptions,
                          tracks);
      }

      // The final mixture is only available in a column of the track container. Fit into a
      // container with that column, and copy the track without it into the output container.
      TrackRefit::TrackContainer gsfTracks(std::make_shared<Acts::VectorTrackContainer>(),
                                           std::make_shared<Acts::VectorMultiTrajectory>());
      const std::string column{Acts::GsfConstants::kFinalMultiComponentStateColumn};
      gsfTracks.addColumn<Acts::GsfConstants::FinalMultiComponentState>(column);
      gsfOptions.finalMultiComponentStateColumn =
          Acts::GsfConstants::kFinalMultiComponentStateColumn;

      auto result = fitter.fit(sourceLinks.begin(), sourceLinks.end(), initialParameters,
                               gsfOptions, gsfTracks);
      if (!result.ok()) {
        return result.error();
      }
      const auto& gsfTrack = result.value();

      auto track = tracks.makeTrack();
      for (const auto& state : gsfTrack.trackStatesReversed()) {
        auto copy = track.appendTrackState(state.getMask());
        copy.copyFrom(state, Acts::TrackStatePropMask::All, true);
      }
      track.reverseTrackStates();
      track.setParticleHypothesis(gsfTrack.particleHypothesis());
      track.nMeasurements() = gsfTrack.nMeasurements();
      track.nHoles()        = gsfTrack.nHoles();
      track.nOutliers()     = gsfTrack.nOutliers();
      track.nSharedHits()   = gsfTrack.nSharedHits();
      track.chi2()          = gsfTrack.chi2();
      track.nDoF()          = gsfTrack.nDoF();

      // Parameters and covariance of the component with the largest weight (the first on ties)
      const auto& mixture =
          gsfTrack.template component<Acts::GsfConstants::FinalMultiComponentState>(
              Acts::GsfConstants::kFinalMultiComponentStateColumn);
      if (!gsfTrack.hasReferenceSurface() || !mixture.has_value() || mixture->empty() ||
          !mixture->hasCovariance()) {
        return Acts::GsfError::NoMeasurementStatesCreatedFinal;
      }
      const auto& weights = mixture->weights();
      const auto imax     = static_cast<std::size_t>(
          std::distance(weights.begin(), std::max_element(weights.begin(), weights.end())));
      track.setReferenceSurface(gsfTrack.referenceSurface().getSharedPtr());
      track.parameters() = mixture->parameters().at(imax);
      track.covariance() = mixture->covariances().at(imax);
      return track;
    }
  };

} // namespace

std::shared_ptr<TrackRefit::TrackFitterFunction>
TrackRefit::makeGsfFitterFunction(std::shared_ptr<const Acts::TrackingGeometry> trackingGeometry,
                                  std::shared_ptr<const Acts::MagneticFieldProvider> magneticField,
                                  std::size_t maxComponents, double weightCutoff,
                                  GsfMergeMethod mergeMethod, const Acts::Logger& logger) {
  MultiStepper stepper(std::move(magneticField), logger.cloneWithSuffix("MultiStepper"));
  Navigator::Config cfg{.trackingGeometry = trackingGeometry};
  cfg.resolvePassive   = false;
  cfg.resolveMaterial  = true;
  cfg.resolveSensitive = true;
  Navigator navigator(cfg, logger.cloneWithSuffix("Navigator"));

  Propagator propagator(std::move(stepper), std::move(navigator),
                        logger.cloneWithSuffix("Propagator"));

  // Clamp x/X0 to the range of the parameterization rather than fail outside of it
  auto betheHeitler = std::make_shared<const Acts::PolynomialBetheHeitlerApprox>(
      Acts::makeDefaultBetheHeitlerApprox(/* clampToRange = */ true));

  Fitter fitter(std::move(propagator), std::move(betheHeitler), logger.cloneWithSuffix("GSF"));

  return std::make_shared<GsfFitterFunctionImpl>(std::move(fitter), std::move(trackingGeometry),
                                                 maxComponents, weightCutoff, mergeMethod);
}

} // namespace eicrecon
