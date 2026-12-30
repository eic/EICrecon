// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#include <Acts/Definitions/Direction.hpp>
#include <Acts/Definitions/TrackParametrization.hpp>
#include <Acts/EventData/TrackStatePropMask.hpp> // IWYU pragma: keep
#include <Acts/EventData/VectorMultiTrajectory.hpp>
#include <Acts/Geometry/TrackingGeometry.hpp>
#include <Acts/MagneticField/MagneticFieldProvider.hpp>
#include <Acts/Propagator/EigenStepper.hpp>
#include <Acts/Propagator/Navigator.hpp>
#include <Acts/Propagator/Propagator.hpp>
#include <Acts/TrackFitting/GainMatrixUpdater.hpp>
#include <Acts/TrackFitting/KalmanFitter.hpp>
#include <Acts/TrackFitting/MbfSmoother.hpp>
#include <Acts/Utilities/Helpers.hpp>
#include <Acts/Utilities/Logger.hpp>
#include <Acts/Utilities/MathHelpers.hpp>
#include <ActsExamples/EventData/IndexSourceLink.hpp>
#include <Eigen/Core>
#include <Eigen/Geometry>
#include <any>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "EDM4eicMeasurementCalibrator.h"
#include "TrackRefit.h"

namespace eicrecon {

namespace {

  using Stepper    = Acts::EigenStepper<>;
  using Navigator  = Acts::Navigator;
  using Propagator = Acts::Propagator<Stepper, Navigator>;
  using Fitter     = Acts::KalmanFitter<Propagator, Acts::VectorMultiTrajectory>;

  /// Kalman filter with the gain-matrix updater and the modified Bryson-Frazier (mBF) smoother,
  /// which is the CKFTracking default. The mBF smoother does not invert the full predicted
  /// covariance, which is ill-conditioned with an uninformative starting time (initialTimeError).
  /// Navigation is the same as in CKFTracking (standard navigator over sensitive and material
  /// surfaces), with the measurement surfaces of the track added as external surfaces, so the
  /// refit sees the same material as the track finding.
  struct KalmanFitterFunctionImpl final : public TrackRefit::TrackFitterFunction {
    Fitter fitter;
    std::shared_ptr<const Acts::TrackingGeometry> trackingGeometry;
    Acts::GainMatrixUpdater updater;
    Acts::MbfSmoother smoother;

    KalmanFitterFunctionImpl(Fitter&& f, std::shared_ptr<const Acts::TrackingGeometry> tg)
        : fitter(std::move(f)), trackingGeometry(std::move(tg)) {}

    TrackRefit::FitResult operator()(const std::vector<Acts::SourceLink>& sourceLinks,
                                     const Acts::BoundTrackParameters& initialParameters,
                                     const TrackRefit::FitterOptions& options,
                                     const EDM4eicMeasurementCalibrator& calibrator,
                                     TrackRefit::TrackContainer& tracks) const override {
      const ActsExamples::IndexSourceLinkSurfaceAccessor surfaceAccessor{*trackingGeometry};

      Acts::KalmanFitterExtensions<Acts::VectorMultiTrajectory> extensions;
      extensions.calibrator.connect<&EDM4eicMeasurementCalibrator::calibrate>(&calibrator);
      extensions.updater.connect<&Acts::GainMatrixUpdater::operator()<Acts::VectorMultiTrajectory>>(
          &updater);
      extensions.smoother.connect<&Acts::MbfSmoother::operator()<Acts::VectorMultiTrajectory>>(
          &smoother);
      extensions.surfaceAccessor.connect<&ActsExamples::IndexSourceLinkSurfaceAccessor::operator()>(
          &surfaceAccessor);

      // No reference surface: the KalmanFitter extrapolates to it with the particle hypothesis
      // of the output track, which it sets only from Acts v49, and with propagator Options<>
      // without a MaterialInteractor (still so in Acts v49.1), so without multiple scattering or
      // energy loss between the innermost measurement and the reference surface (e.g. the beam
      // pipe). The caller sets the hypothesis and extrapolates with material, as in CKFTracking.
      const Acts::KalmanFitterOptions<Acts::VectorMultiTrajectory> kfOptions(
          options.geoContext, options.magFieldContext, options.calibrationContext, extensions,
          options.propagatorPlainOptions, nullptr, /* multipleScattering = */ true,
          /* energyLoss = */ true);

      return fitter.fit(sourceLinks.begin(), sourceLinks.end(), initialParameters, kfOptions,
                        tracks);
    }
  };

} // namespace

std::shared_ptr<TrackRefit::TrackFitterFunction> TrackRefit::makeKalmanFitterFunction(
    std::shared_ptr<const Acts::TrackingGeometry> trackingGeometry,
    std::shared_ptr<const Acts::MagneticFieldProvider> magneticField, const Acts::Logger& logger) {
  Stepper stepper(std::move(magneticField));
  Navigator::Config cfg{.trackingGeometry = trackingGeometry};
  cfg.resolvePassive   = false;
  cfg.resolveMaterial  = true;
  cfg.resolveSensitive = true;
  Navigator navigator(cfg, logger.cloneWithSuffix("Navigator"));

  Propagator propagator(std::move(stepper), std::move(navigator),
                        logger.cloneWithSuffix("Propagator"));
  Fitter fitter(std::move(propagator), logger.cloneWithSuffix("KalmanFitter"));

  return std::make_shared<KalmanFitterFunctionImpl>(std::move(fitter), std::move(trackingGeometry));
}

} // namespace eicrecon
