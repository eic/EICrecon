// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#include "TrackRefit.h"

#include <Acts/Definitions/ParticleData.hpp>
#include <Acts/Definitions/PdgParticle.hpp>
#include <Acts/Definitions/TrackParametrization.hpp>
#include <Acts/Definitions/Units.hpp>
#include <Acts/EventData/MeasurementHelpers.hpp>
#include <Acts/EventData/ParticleHypothesis.hpp>
#include <Acts/EventData/ProxyAccessor.hpp>
#include <Acts/EventData/SourceLink.hpp>
#include <Acts/EventData/TrackStatePropMask.hpp>
#include <Acts/Utilities/MathHelpers.hpp>
#include <edm4eic/Cov3f.h>
#include <podio/detail/LinkCollectionIterator.h>
#if Acts_VERSION_MAJOR >= 46
#include <Acts/EventData/BoundTrackParameters.hpp>
#else
#include <Acts/EventData/TrackParameters.hpp>
#endif
#include <Acts/EventData/TrackProxy.hpp>
#include <Acts/EventData/VectorMultiTrajectory.hpp>
#include <Acts/EventData/VectorTrackContainer.hpp>
#include <Acts/Propagator/ActorList.hpp>
#if __has_include(<Acts/Propagator/DefaultActor.hpp>)
#include <Acts/Propagator/DefaultActor.hpp>
#endif
#include <Acts/Propagator/EigenStepper.hpp>
#include <Acts/Propagator/MaterialInteractor.hpp>
#include <Acts/Propagator/Navigator.hpp>
#include <Acts/Propagator/Propagator.hpp>
#include <Acts/Propagator/PropagatorOptions.hpp>
#if !__has_include(<Acts/Propagator/DefaultActor.hpp>)
#include <Acts/Propagator/StandardAborters.hpp>
#endif
#include <Acts/Surfaces/Surface.hpp>
#include <Acts/Utilities/Logger.hpp>
#include <Acts/Utilities/TrackHelpers.hpp>
#include <ActsExamples/EventData/IndexSourceLink.hpp>
#include <ActsExamples/EventData/Track.hpp>
#include <edm4eic/MCRecoTrackParticleLinkCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4eic/TrackCollection.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/MCParticle.h>
#include <fmt/ranges.h>
#include <podio/ObjectID.h>
#include <podio/RelationRange.h>
#include <spdlog/common.h>
#include <Eigen/Geometry>
#include <Eigen/LU> // IWYU pragma: keep
#include <any>
#include <cmath>
#include <cstdlib>
#include <format>
#include <initializer_list>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

#include "ActsGeometryProvider.h"
#include "EDM4eicMeasurementCalibrator.h"
#include "extensions/spdlog/SpdlogToActs.h"

namespace eicrecon {

int TrackRefit::resolveHypothesisPdg(int truthPdg, int recoPdg, int defaultPdg, int inputPdg) {
  for (const int pdg : {truthPdg, recoPdg, defaultPdg, inputPdg}) {
    if (pdg != 0) {
      return std::abs(pdg);
    }
  }
  return 0;
}

std::optional<Acts::ParticleHypothesis> TrackRefit::particleHypothesisFromPdg(int pdg) {
  if (pdg == 0) {
    return std::nullopt;
  }
  const auto abs_pdg = Acts::makeAbsolutePdgParticle(static_cast<Acts::PdgParticle>(pdg));
  const auto mass    = Acts::findMass(abs_pdg);
  const auto charge  = Acts::findCharge(abs_pdg);
  if (!mass.has_value() || !charge.has_value() || *charge == 0) {
    return std::nullopt;
  }
  return Acts::ParticleHypothesis(abs_pdg);
}

Acts::BoundMatrix TrackRefit::startCovariance(const Acts::BoundMatrix& cov, double factor,
                                              std::optional<double> timeVariance) {
  Acts::BoundVector scale  = Acts::BoundVector::Constant(std::sqrt(factor));
  scale[Acts::eBoundTime]  = 1.;
  Acts::BoundMatrix result = scale.asDiagonal() * cov * scale.asDiagonal();
  if (timeVariance.has_value()) {
    result.row(Acts::eBoundTime).setZero();
    result.col(Acts::eBoundTime).setZero();
    result(Acts::eBoundTime, Acts::eBoundTime) = *timeVariance;
  }
  return result;
}

TrackRefit::TrackAction TrackRefit::actionBeforeFit(bool hypothesisChanged,
                                                    bool skipUnchangedHypothesis) {
  return (!hypothesisChanged && skipUnchangedHypothesis) ? TrackAction::kCopyInput
                                                         : TrackAction::kRefit;
}

TrackRefit::TrackAction TrackRefit::actionAfterFailedFit(bool dropFailedTracks) {
  return dropFailedTracks ? TrackAction::kDrop : TrackAction::kCopyInput;
}

void TrackRefit::init() {
  m_acts_logger = Acts::getDefaultLogger(
      "TrackRefit", eicrecon::SpdlogToActsLevel(static_cast<spdlog::level::level_enum>(level())));

  if (m_cfg.defaultPdg != 0 && !particleHypothesisFromPdg(m_cfg.defaultPdg).has_value()) {
    throw std::runtime_error(std::format(
        "TrackRefit default PDG {} is not a charged particle known to Acts", m_cfg.defaultPdg));
  }
  if (!(m_cfg.initialTimeError > 0.)) {
    throw std::runtime_error(
        std::format("TrackRefit initial time error {} must be > 0", m_cfg.initialTimeError));
  }
  if (!(m_cfg.covarianceInflation >= 1.)) {
    throw std::runtime_error(
        std::format("TrackRefit covariance inflation {} must be >= 1", m_cfg.covarianceInflation));
  }

  if (m_cfg.gsfMaxComponents < 1) {
    throw std::runtime_error(std::format(
        "TrackRefit GSF maximum number of components {} must be >= 1", m_cfg.gsfMaxComponents));
  }
  if (m_cfg.gsfWeightCutoff < 0. || m_cfg.gsfWeightCutoff >= 1.) {
    throw std::runtime_error(
        std::format("TrackRefit GSF weight cutoff {} must be in [0, 1)", m_cfg.gsfWeightCutoff));
  }

  if (m_cfg.electronFitter == "gsf") {
    m_useGsfForElectrons = true;
  } else if (m_cfg.electronFitter == "kf") {
    m_useGsfForElectrons = false;
  } else {
    throw std::runtime_error(std::format(
        "TrackRefit electron fitter '{}' is not one of 'gsf', 'kf'", m_cfg.electronFitter));
  }

  GsfMergeMethod merge_method = GsfMergeMethod::kMaxWeight;
  if (m_cfg.gsfMergeMethod == "mean") {
    merge_method = GsfMergeMethod::kMean;
  } else if (m_cfg.gsfMergeMethod == "maxweightcomponent") {
    merge_method = GsfMergeMethod::kMaxWeightComponent;
  } else if (m_cfg.gsfMergeMethod != "maxweight") {
    throw std::runtime_error(std::format(
        "TrackRefit GSF merge method '{}' is not one of 'maxweight', 'mean', 'maxweightcomponent'",
        m_cfg.gsfMergeMethod));
  }

  m_kfFunction = makeKalmanFitterFunction(m_geoSvc->trackingGeometry(),
                                          m_geoSvc->getFieldProvider(), acts_logger());
  if (m_useGsfForElectrons) {
    m_gsfFunction = makeGsfFitterFunction(m_geoSvc->trackingGeometry(),
                                          m_geoSvc->getFieldProvider(), m_cfg.gsfMaxComponents,
                                          m_cfg.gsfWeightCutoff, merge_method, acts_logger());
  }

  // Detectors whose measurements include time
  m_timeSystemIDs = m_geoSvc->geometryIdExtrasForReadouts(m_cfg.timeReadouts);
  if (!m_cfg.timeReadouts.empty()) {
    info("Including time for readouts {} (system IDs {})", fmt::join(m_cfg.timeReadouts, ", "),
         fmt::join(m_timeSystemIDs, ", "));
  }
}

TrackRefit::PidPdgs
TrackRefit::pidPdgPerTrack(std::size_t nTracks, const edm4eic::TrackCollection* tracks,
                           const edm4eic::ReconstructedParticleCollection* particles,
                           const edm4eic::MCRecoTrackParticleLinkCollection* links) const {
  PidPdgs pdgs{.truth = std::vector<int>(nTracks, 0), .reco = std::vector<int>(nTracks, 0)};
  const bool use_links = m_cfg.useTruthPID && links != nullptr;
  if (tracks == nullptr || (particles == nullptr && !use_links)) {
    return pdgs;
  }
  if (tracks->size() != nTracks) {
    warning("Input tracks ({}) do not match the input Acts tracks ({}); ignoring PID inputs",
            tracks->size(), nTracks);
    return pdgs;
  }

  // Index of a track in the input track collection, if it is one of them
  const auto track_index = [&](const podio::ObjectID& id) -> std::optional<std::size_t> {
    if (id.collectionID != tracks->getID() || id.index < 0 ||
        std::cmp_greater_equal(id.index, nTracks)) {
      return std::nullopt;
    }
    return static_cast<std::size_t>(id.index);
  };

  // Truth PID: the MCParticle with the largest link weight (the first one on ties)
  if (use_links) {
    std::vector<float> weights(nTracks, 0.);
    for (const auto& link : *links) {
      const auto index = track_index(link.getFrom().getObjectID());
      if (!index.has_value() || !link.getTo().isAvailable()) {
        continue;
      }
      if (pdgs.truth[*index] == 0 || link.getWeight() > weights[*index]) {
        weights[*index]    = link.getWeight();
        pdgs.truth[*index] = link.getTo().getPDG();
      }
    }
  }

  // Reconstructed PID: the first particle with a PDG that uses the track
  if (particles != nullptr) {
    for (const auto& particle : *particles) {
      if (particle.getPDG() == 0) {
        continue;
      }
      for (const auto& track : particle.getTracks()) {
        const auto index = track_index(track.getObjectID());
        if (index.has_value() && pdgs.reco[*index] == 0) {
          pdgs.reco[*index] = particle.getPDG();
        }
      }
    }
  }
  return pdgs;
}

void TrackRefit::process(const Input& input, const Output& output) const {
  const auto [meas2Ds, input_track_states, input_tracks, tracks, particles, links] = input;
  auto [output_track_states, output_tracks]                                        = output;

  // Input track container (copies of the inputs, as in ActsToTracks and AmbiguitySolver)
  ActsExamples::ConstTrackContainer input_container(
      std::make_shared<Acts::ConstVectorTrackContainer>(*input_tracks),
      std::make_shared<Acts::ConstVectorMultiTrajectory>(*input_track_states));

  // Output track container, with the dynamic columns (such as the seed number) of the input
  ActsExamples::TrackContainer output_container(std::make_shared<Acts::VectorTrackContainer>(),
                                                std::make_shared<Acts::VectorMultiTrajectory>());
  output_container.ensureDynamicColumns(input_container);
  // Temporary container for one fit, so that a failed fit leaves nothing in the output
  ActsExamples::TrackContainer fit_container(std::make_shared<Acts::VectorTrackContainer>(),
                                             std::make_shared<Acts::VectorMultiTrajectory>());
  fit_container.ensureDynamicColumns(input_container);

  const std::size_t n_tracks = input_container.size();
  if (n_tracks == 0) {
    *output_track_states =
        new Acts::ConstVectorMultiTrajectory(std::move(output_container.trackStateContainer()));
    *output_tracks = new Acts::ConstVectorTrackContainer(std::move(output_container.container()));
    return;
  }

  // Time-enabled calibration requires a valid time uncertainty on every measurement that uses it
  const auto invalid_time = findInvalidTimeMeasurement(*meas2Ds, m_timeSystemIDs);
  if (invalid_time.has_value()) {
    const auto& meas2D = (*meas2Ds)[*invalid_time];
    error("Time is enabled but measurement on surface {} has invalid time variance {}; "
          "no track is refitted in this event",
          meas2D.getSurface(), meas2D.getCovariance().zz);
  }

  const PidPdgs pid_pdgs = pidPdgPerTrack(n_tracks, tracks, particles, links);

  // Contexts and options
  const auto& gctx = m_geoSvc->getActsGeometryContext();
  const auto& mctx = m_geoSvc->getActsMagneticFieldContext();
  const auto& cctx = m_geoSvc->getActsCalibrationContext();

  Acts::PropagatorPlainOptions plain_options(gctx, mctx);
  plain_options.maxSteps = 10000;

  const EDM4eicMeasurementCalibrator calibrator{meas2Ds, m_timeSystemIDs};

  const double initial_time_variance =
      std::pow(m_cfg.initialTimeError / edm4eic::unit::ns * Acts::UnitConstants::ns, 2);

  // Extrapolation of the KF result to the reference surface, as in CKFTracking
  using Extrapolator = Acts::Propagator<Acts::EigenStepper<>, Acts::Navigator>;
#if __has_include(<Acts/Propagator/DefaultActor.hpp>)
  using ExtrapolatorOptions =
      Extrapolator::template Options<Acts::ActorList<Acts::DefaultActor, Acts::MaterialInteractor>>;
#else
  using ExtrapolatorOptions = Extrapolator::template Options<
      Acts::ActorList<Acts::MaterialInteractor, Acts::EndOfWorldReached>>;
#endif
  const Extrapolator extrapolator(
      Acts::EigenStepper<>(m_geoSvc->getFieldProvider()),
      Acts::Navigator({.trackingGeometry = m_geoSvc->trackingGeometry()},
                      acts_logger().cloneWithSuffix("Navigator")),
      acts_logger().cloneWithSuffix("Propagator"));
  ExtrapolatorOptions extrapolation_options(gctx, mctx);
#if __has_include(<Acts/Propagator/DefaultActor.hpp>)
  extrapolation_options.stopAtEndOfWorld = true;
#endif

  // Seed number column (other dynamic columns of refitted tracks keep their default values)
  const bool has_seed_column = input_container.hasColumn("seed");
  const Acts::ConstProxyAccessor<unsigned int> input_seed("seed");
  Acts::ProxyAccessor<unsigned int> output_seed("seed");

  std::size_t n_refit = 0;
  std::size_t n_kept  = 0;
  std::size_t n_drop  = 0;

  for (std::size_t itrack = 0; itrack < n_tracks; ++itrack) {
    const auto input_track = input_container.getTrack(itrack);

    // Hypothesis
    const auto input_hypothesis = input_track.particleHypothesis();
    const int input_pdg         = static_cast<int>(input_hypothesis.absolutePdg());
    const int pdg   = resolveHypothesisPdg(pid_pdgs.truth[itrack], pid_pdgs.reco[itrack],
                                           m_cfg.defaultPdg, input_pdg);
    auto hypothesis = particleHypothesisFromPdg(pdg);
    if (!hypothesis.has_value()) {
      debug("Track {}: PDG {} is not a charged particle known to Acts, keeping PDG {}", itrack, pdg,
            input_pdg);
      hypothesis = input_hypothesis;
    }
    const bool changed = hypothesis->absolutePdg() != input_hypothesis.absolutePdg();

    TrackAction action = actionBeforeFit(changed, m_cfg.skipUnchangedHypothesis);

    if (action == TrackAction::kRefit) {
      fit_container.clear();
      const auto refitted = [&]() -> std::optional<TrackProxy> {
        if (invalid_time.has_value()) {
          return std::nullopt;
        }
        if (!input_track.hasReferenceSurface()) {
          debug("Track {} has no reference surface, not refitted", itrack);
          return std::nullopt;
        }
        const auto source_links = measurementSourceLinks(input_track);
        if (source_links.empty()) {
          debug("Track {} has no measurements, not refitted", itrack);
          return std::nullopt;
        }

        // Uninformative starting time for tracks with time measurements
        bool has_time = false;
        for (const auto& source_link : source_links) {
          const auto index = source_link.get<ActsExamples::IndexSourceLink>().index();
          has_time         = has_time || measurementUsesTime((*meas2Ds)[index], m_timeSystemIDs);
        }

        const Acts::BoundTrackParameters initial_parameters(
            input_track.referenceSurface().getSharedPtr(), input_track.parameters(),
            startCovariance(input_track.covariance(), m_cfg.covarianceInflation,
                            has_time ? std::optional(initial_time_variance) : std::nullopt),
            *hypothesis);

        const FitterOptions options{.geoContext             = gctx,
                                    .magFieldContext        = mctx,
                                    .calibrationContext     = cctx,
                                    .referenceSurface       = &input_track.referenceSurface(),
                                    .propagatorPlainOptions = plain_options};

        const bool use_gsf =
            m_useGsfForElectrons && hypothesis->absolutePdg() == Acts::PdgParticle::eElectron;
        const auto& fitter = use_gsf ? *m_gsfFunction : *m_kfFunction;

        auto result = fitter(source_links, initial_parameters, options, calibrator, fit_container);
        if (!result.ok()) {
          debug("Track {}: {} refit as PDG {} failed: {}", itrack, use_gsf ? "GSF" : "KF",
                static_cast<int>(hypothesis->absolutePdg()), result.error().message());
          return std::nullopt;
        }
        auto track = result.value();
        // The fitters set the hypothesis on the output track only from Acts v49 (harmless after)
        track.setParticleHypothesis(*hypothesis);

        if (!track.hasReferenceSurface()) {
          auto extrapolation = Acts::extrapolateTrackToReferenceSurface(
              track, input_track.referenceSurface(), extrapolator, extrapolation_options,
              Acts::TrackExtrapolationStrategy::firstOrLast, acts_logger());
          if (!extrapolation.ok()) {
            debug("Track {}: extrapolation after the refit failed: {}", itrack,
                  extrapolation.error().message());
            return std::nullopt;
          }
        }
        if (!track.parameters().allFinite() || !track.covariance().allFinite()) {
          debug("Track {}: refit gave non-finite parameters", itrack);
          return std::nullopt;
        }
        return track;
      }();

      if (refitted.has_value()) {
        auto output_track = output_container.makeTrack();
        output_track.copyFrom(*refitted);
        // The seed number, used by ActsToTracks, comes from the input track
        if (has_seed_column) {
          output_seed(output_track) = input_seed(input_track);
        }
        ++n_refit;
        trace("Track {}: refitted as PDG {}, q/p {} -> {} /GeV", itrack,
              static_cast<int>(hypothesis->absolutePdg()),
              input_track.parameters()[Acts::eBoundQOverP] * Acts::UnitConstants::GeV,
              output_track.parameters()[Acts::eBoundQOverP] * Acts::UnitConstants::GeV);
        continue;
      }
      action = actionAfterFailedFit(m_cfg.dropFailedTracks);
    }

    if (action == TrackAction::kCopyInput) {
      auto output_track = output_container.makeTrack();
      output_track.copyFrom(input_track);
      ++n_kept;
    } else {
      ++n_drop;
    }
  }

  debug("Refitted {} of {} tracks, kept {} unchanged, dropped {}", n_refit, n_tracks, n_kept,
        n_drop);

  *output_track_states =
      new Acts::ConstVectorMultiTrajectory(std::move(output_container.trackStateContainer()));
  *output_tracks = new Acts::ConstVectorTrackContainer(std::move(output_container.container()));
}

} // namespace eicrecon
