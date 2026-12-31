// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024 - 2025 Whitney Armstrong, Wouter Deconinck, Dmitry Romanov, Shujie Li, Dmitry Kalinkin

#include <Acts/Definitions/Algebra.hpp>
#include <Acts/Definitions/TrackParametrization.hpp>
#include <Acts/Definitions/Units.hpp>
#include <Acts/EventData/MultiTrajectoryHelpers.hpp>
#include <Acts/EventData/ParticleHypothesis.hpp>
#include <Acts/EventData/ProxyAccessor.hpp>
#include <Acts/EventData/SourceLink.hpp>
#include <Acts/EventData/TrackProxy.hpp>
#include <Acts/EventData/VectorMultiTrajectory.hpp>
#include <Acts/Geometry/GeometryContext.hpp>
#include <Acts/Geometry/GeometryIdentifier.hpp>
#include <Acts/Surfaces/Surface.hpp>
#include <Acts/Utilities/UnitVectors.hpp>
#include <ActsExamples/EventData/IndexSourceLink.hpp>
#include <ActsExamples/EventData/Track.hpp>
#include <Eigen/Core>
#include <edm4eic/Cov6f.h>
#include <edm4eic/RawTrackerHit.h>
#include <edm4eic/TrackerHit.h>
#include <edm4hep/CaloHitContribution.h>
#include <edm4hep/MCParticleCollection.h>
#include <edm4hep/SimCalorimeterHit.h>
#include <edm4hep/SimTrackerHit.h>
#include <edm4hep/Vector2f.h>
#include <edm4hep/Vector3f.h>
#include <edm4hep/utils/vector_utils.h>
#include <podio/ObjectID.h>
#include <podio/RelationRange.h>
#include <podio/detail/Link.h>
#include <podio/detail/LinkCollectionImpl.h>
#include <any>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ActsToTracks.h"
#include "extensions/edm4eic/EDM4eicToActs.h"

namespace eicrecon {

// Custom comparator for MCParticle that uses deterministic ObjectID-based comparison
// instead of podio's default memory-address-based comparison
namespace {
  struct MCParticleCompare {
    bool operator()(const edm4hep::MCParticle& p_a, const edm4hep::MCParticle& p_b) const {
      // Compare particles by ObjectID for deterministic ordering
      auto id_a = p_a.getObjectID();
      auto id_b = p_b.getObjectID();
      if (id_a.collectionID != id_b.collectionID) {
        return id_a.collectionID < id_b.collectionID;
      }
      return id_a.index < id_b.index;
    }
  };

  // Bound covariance -> [x,y,z,px,py,pz], via the surface's bound-to-free Jacobian (rank 5)
  // Note: this covariance is a linear approximation (J C J^T) with rank 5 (perigee condition);
  // use a pseudo-inverse to invert it. For forward tracks (|eta| > 2.5) it is non-linear in the
  // momentum part (see EICrecon#3024 and tracking/vertexing WG meeting 11/05/2026); for fits, prefer the perigee TrackParameters.
  edm4eic::Cov6f cartesianCovariance(const Acts::BoundVector& par, const Acts::BoundMatrix& cov,
                                     const Acts::BoundToFreeMatrix& boundToFree) {
    const Acts::Vector3 direction =
        Acts::makeDirectionFromPhiTheta(par[Acts::eBoundPhi], par[Acts::eBoundTheta]);
    const double qOverP = par[Acts::eBoundQOverP];
    const double p      = std::abs(1.0 / qOverP);
    Eigen::Matrix<double, 6, Acts::eFreeSize> freeToCart =
        Eigen::Matrix<double, 6, Acts::eFreeSize>::Zero();
    freeToCart.block<3, 3>(0, Acts::eFreePos0)         = Eigen::Matrix3d::Identity();
    freeToCart.block<3, 3>(3, Acts::eFreeDir0)         = p * Eigen::Matrix3d::Identity();
    freeToCart.block<3, 1>(3, Acts::eFreeQOverP)       = -p / qOverP * direction;
    const Eigen::Matrix<double, 6, Acts::eBoundSize> J = freeToCart * boundToFree;
    const Eigen::Matrix<double, 6, 6> C                = J * cov * J.transpose();

    const std::array<double, 6> unit{Acts::UnitConstants::mm,  Acts::UnitConstants::mm,
                                     Acts::UnitConstants::mm,  Acts::UnitConstants::GeV,
                                     Acts::UnitConstants::GeV, Acts::UnitConstants::GeV};
    edm4eic::Cov6f out;
    for (unsigned int i = 0; i < 6; ++i) {
      for (unsigned int j = i; j < 6; ++j) {
        out(i, j) = static_cast<float>(C(i, j) / unit.at(i) / unit.at(j));
      }
    }
    return out;
  }
} // namespace

void ActsToTracks::init() {}

void ActsToTracks::process(const Input& input, const Output& output) const {
  const auto [meas2Ds, track_seeds, acts_track_states, acts_tracks, raw_hit_assocs, sim_calo_hits] =
      input;
  auto [trajectories, track_parameters, tracks, tracks_links, tracks_assoc] = output;

  // Tracker hits made from calorimeter hits have no raw tracker hit; find their simulated hits
  // by cell. This is unambiguous as long as the digitization makes one raw hit per cell (no
  // integrationWindow), as for the imaging layers of the barrel ECal. The simulated hits are used
  // instead of the calorimeter raw hit links, since those lead to hits for which the particle of
  // the contributions was replaced by its primary ancestor (SimCalorimeterHitProcessor), which
  // is not the particle that a SimTrackerHit refers to.
  std::unordered_multimap<std::uint64_t, edm4hep::SimCalorimeterHit> sim_calo_hits_by_cell;
  for (const auto& collection : sim_calo_hits) {
    for (const auto& sim_calo_hit : *collection) {
      sim_calo_hits_by_cell.emplace(sim_calo_hit.getCellID(), sim_calo_hit);
    }
  }

  // Without any truth in the event (e.g. data) there are no links and associations. The raw hit
  // associations can be an empty collection in that case, since they are collected from several
  // optional collections.
  const bool has_truth =
      (raw_hit_assocs != nullptr && !raw_hit_assocs->empty()) || !sim_calo_hits_by_cell.empty();

  // Create accessor for seed number dynamic column
  Acts::ConstProxyAccessor<unsigned int> seedNumber("seed");

  // Construct ActsExamples::ConstTrackContainer from underlying containers
  auto trackStateContainer = std::make_shared<Acts::ConstVectorMultiTrajectory>(*acts_track_states);
  auto trackContainer      = std::make_shared<Acts::ConstVectorTrackContainer>(*acts_tracks);
  ActsExamples::ConstTrackContainer acts_track_container(trackContainer, trackStateContainer);

  // Loop over tracks
  for (const auto& track : acts_track_container) {
    // Collect the trajectory summary info
    auto trajectoryState = Acts::MultiTrajectoryHelpers::trajectoryState(
        acts_track_container.trackStateContainer(), track.tipIndex());

    // Create trajectory
    auto trajectory = trajectories->create();
    trajectory.setNMeasurements(trajectoryState.nMeasurements);
    trajectory.setNStates(trajectoryState.nStates);
    trajectory.setNOutliers(trajectoryState.nOutliers);
    trajectory.setNHoles(trajectoryState.nHoles);
    trajectory.setNSharedHits(trajectoryState.nSharedHits);

    // Set the seed that was used to obtain this track
    unsigned int iseed = seedNumber(track);
    if (iseed < track_seeds->size()) {
      trajectory.setSeed((*track_seeds)[iseed]);
    } else {
      warning("ActsToTracks: seed index {} is out of bounds (track_seeds size = {}), seed will not "
              "be set for this trajectory",
              iseed, track_seeds->size());
    }

    debug("trajectory state, measurement, outlier, hole: {} {} {} {}", trajectoryState.nStates,
          trajectoryState.nMeasurements, trajectoryState.nOutliers, trajectoryState.nHoles);

    for (const auto& measurementChi2 : trajectoryState.measurementChi2) {
      trajectory.addToMeasurementChi2(measurementChi2);
    }

    for (const auto& outlierChi2 : trajectoryState.outlierChi2) {
      trajectory.addToOutlierChi2(outlierChi2);
    }

    // Get the fitted track parameter
    const auto& parameter  = track.parameters();
    const auto& covariance = track.covariance();

    auto pars = track_parameters->create();
    pars.setType(0); // type: track head --> 0
    pars.setLoc({static_cast<float>(parameter[Acts::eBoundLoc0] / Acts::UnitConstants::mm),
                 static_cast<float>(parameter[Acts::eBoundLoc1] / Acts::UnitConstants::mm)});
    pars.setTheta(static_cast<float>(parameter[Acts::eBoundTheta] / Acts::UnitConstants::rad));
    pars.setPhi(static_cast<float>(parameter[Acts::eBoundPhi] / Acts::UnitConstants::rad));
    pars.setQOverP(static_cast<float>(parameter[Acts::eBoundQOverP] * Acts::UnitConstants::GeV));
    pars.setTime(static_cast<float>(parameter[Acts::eBoundTime] / Acts::UnitConstants::ns));
    edm4eic::Cov6f cov;
    for (std::size_t i = 0; const auto& [a, x] : edm4eic_indexed_units) {
      for (std::size_t j = 0; const auto& [b, y] : edm4eic_indexed_units) {
        // FIXME why not pars.getCovariance()(i,j) = covariance(a,b) / x / y;
        cov(i, j) = covariance(a, b) / x / y;
        ++j;
      }
      ++i;
    }
    pars.setCovariance(cov);

    trajectory.addToTrackParameters(pars);

    // Fill tracks
    auto track_out = tracks->create();
    track_out.setType( // Flag that defines the type of track
        pars.getType());

    // Compute 3D position from perigee local coordinates via localToGlobal.
    // A default GeometryContext is sufficient here: the perigee surface is
    // defined purely by its center point and carries no alignment data.
    const auto gctx = Acts::GeometryContext::dangerouslyDefaultConstruct();
    const Acts::Vector2 localPos{parameter[Acts::eBoundLoc0], parameter[Acts::eBoundLoc1]};
    const Acts::Vector3 direction =
        Acts::makeDirectionFromPhiTheta(parameter[Acts::eBoundPhi], parameter[Acts::eBoundTheta]);
    const Acts::Vector3 globalPos =
        track.referenceSurface().localToGlobal(gctx, localPos, direction);
    track_out.setPosition( // Track 3-position at the perigee [mm]
        edm4hep::Vector3f{static_cast<float>(globalPos.x()), static_cast<float>(globalPos.y()),
                          static_cast<float>(globalPos.z())});

    // Compute Cartesian momentum from spherical parameters.
    const double qOverP = parameter[Acts::eBoundQOverP];
    double p_abs        = 0.0;
    if (std::isfinite(qOverP) && qOverP != 0.0) {
      p_abs = std::abs(1.0 / qOverP);
    } else {
      warning("ActsToTracks: track has qOverP={}, which yields non-finite momentum; setting "
              "momentum to zero",
              qOverP);
    }
    const double p = p_abs;
    track_out.setMomentum( // Track 3-momentum at the perigee [GeV]
        edm4hep::utils::sphericalToVector(p, parameter[Acts::eBoundTheta],
                                          parameter[Acts::eBoundPhi]));

    if (p_abs > 0.0) { // Covariance matrix in basis [x,y,z,px,py,pz]
      track_out.setPositionMomentumCovariance(cartesianCovariance(
          parameter, covariance,
          track.referenceSurface().boundToFreeJacobian(gctx, globalPos, direction)));
    }
    track_out.setTime( // Track time at the perigee [ns]
        static_cast<float>(parameter[Acts::eBoundTime] / Acts::UnitConstants::ns));
    track_out.setTimeError( // Error on the track perigee time
        static_cast<float>(sqrt(covariance(Acts::eBoundTime, Acts::eBoundTime))) /
        Acts::UnitConstants::ns);
    const double charge = // Particle charge (0 if qOverP is invalid or zero)
        (std::isfinite(qOverP) && qOverP != 0.0) ? std::copysign(1.0, qOverP) : 0.0;
    track_out.setCharge(charge);
    track_out.setChi2(trajectoryState.chi2Sum); // Total chi2
    track_out.setNdf(trajectoryState.NDF);      // Number of degrees of freedom
    track_out.setPdg(                           // PDG particle ID hypothesis
        track.particleHypothesis().absolutePdg());
    track_out.setTrajectory(trajectory); // Trajectory of this track

    // Determine track association with MCParticle: the weight is the fraction of the hits on
    // the track's measurements that come from the particle. A hit contributed to by several
    // particles is shared equally among them. The fraction of hits without truth (e.g. noise)
    // is the weight of one additional entry without a particle, so the weights sum to 1.
    std::map<edm4hep::MCParticle, double, MCParticleCompare> mcparticle_weight_by_hit_count;
    std::size_t hit_count               = 0;
    std::size_t hit_count_without_truth = 0;

    // save measurement2d to good measurements or outliers according to srclink index
    // fix me: ideally, this should be integrated into multitrajectoryhelper
    // fix me: should say "OutlierMeasurements" instead of "OutlierHits" etc
    for (const auto& state : track.trackStatesReversed()) {
      auto geoID     = state.referenceSurface().geometryId().value();
      auto typeFlags = state.typeFlags();

      // find the associated hit (2D measurement) with state sourcelink index
      // fix me: calibrated or not?
      if (state.hasUncalibratedSourceLink()) {

        std::size_t srclink_index =
            state.getUncalibratedSourceLink().template get<ActsExamples::IndexSourceLink>().index();

        // no hit on this state/surface, skip
        if (typeFlags.isHole()) {
          debug("No hit found on geo id={}", geoID);

        } else {
          auto meas2D = (*meas2Ds)[srclink_index];
          if (typeFlags.isOutlier()) {
            trajectory.addToOutliers_deprecated(meas2D);
            debug("Outlier on geo id={}, index={}, loc={},{}", geoID, srclink_index,
                  meas2D.getLoc().a, meas2D.getLoc().b);
          } else if (typeFlags.isMeasurement()) {
            track_out.addToMeasurements(meas2D);
            trajectory.addToMeasurements_deprecated(meas2D);
            debug("Measurement on geo id={}, index={}, loc={},{}", geoID, srclink_index,
                  meas2D.getLoc().a, meas2D.getLoc().b);

            // Determine track associations if hit associations provided
            if (has_truth) {
              for (const auto& hit : meas2D.getHits()) {
                auto raw_hit = hit.getRawHit();
                std::set<edm4hep::MCParticle, MCParticleCompare> hit_mc_particles;
                const auto add_particle = [&hit_mc_particles](const edm4hep::MCParticle& particle) {
                  if (particle.isAvailable()) {
                    hit_mc_particles.insert(particle);
                  }
                };
                if (!raw_hit.isAvailable()) {
                  const auto [first, last] = sim_calo_hits_by_cell.equal_range(hit.getCellID());
                  for (auto it = first; it != last; ++it) {
                    for (const auto& contribution : it->second.getContributions()) {
                      add_particle(contribution.getParticle());
                    }
                  }
                } else if (raw_hit_assocs != nullptr) {
                  for (const auto raw_hit_assoc : *raw_hit_assocs) {
                    if (raw_hit_assoc.getRawHit() == raw_hit) {
                      add_particle(raw_hit_assoc.getSimHit().getParticle());
                    }
                  }
                }
                ++hit_count;
                if (hit_mc_particles.empty()) {
                  ++hit_count_without_truth;
                }
                for (const auto& mc_particle : hit_mc_particles) {
                  mcparticle_weight_by_hit_count[mc_particle] +=
                      1.0 / static_cast<double>(hit_mc_particles.size());
                }
              }
            }
          }
        }
      }
    }

    // Store track associations if hit associations provided
    // FIXME: not able to check whether optional inputs were provided
    //if (raw_hit_assocs->has_value()) {
    for (const auto& [mcparticle, weight] : mcparticle_weight_by_hit_count) {
      double normalized_weight = weight / static_cast<double>(hit_count);
      auto track_link          = tracks_links->create();
      track_link.setFrom(track_out);
      track_link.setTo(mcparticle);
      track_link.setWeight(normalized_weight);
      auto track_assoc = tracks_assoc->create();
      track_assoc.setRec(track_out);
      track_assoc.setSim(mcparticle);
      track_assoc.setWeight(normalized_weight);
      debug("track {}: mcparticle {} weight {}", track_out.id().index, mcparticle.id().index,
            normalized_weight);
    }
    if (hit_count_without_truth > 0) {
      // The relation to the particle is left unset, and is stored with a negative index
      const double weight =
          static_cast<double>(hit_count_without_truth) / static_cast<double>(hit_count);
      auto track_link = tracks_links->create();
      track_link.setFrom(track_out);
      track_link.setWeight(weight);
      auto track_assoc = tracks_assoc->create();
      track_assoc.setRec(track_out);
      track_assoc.setWeight(weight);
      debug("track {}: no mcparticle, weight {}", track_out.id().index, weight);
    }
    //}
  }
}

} // namespace eicrecon
