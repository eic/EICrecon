// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#include <Acts/Definitions/Algebra.hpp>
#include <Acts/Definitions/TrackParametrization.hpp>
#include <Acts/Definitions/Units.hpp>
#include <Acts/EventData/SourceLink.hpp>
#include <Acts/EventData/TrackStatePropMask.hpp>
#include <Acts/EventData/VectorMultiTrajectory.hpp>
#include <Acts/EventData/VectorTrackContainer.hpp>
#include <Acts/Geometry/GeometryIdentifier.hpp>
#include <Acts/Surfaces/PerigeeSurface.hpp>
#include <Acts/Surfaces/Surface.hpp>
#include <ActsExamples/EventData/Index.hpp>
#include <ActsExamples/EventData/IndexSourceLink.hpp>
#include <ActsExamples/EventData/Track.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <edm4eic/MCRecoTrackParticleAssociationCollection.h>
#include <edm4eic/MCRecoTrackParticleLinkCollection.h>
#include <edm4eic/MCRecoTrackerHitAssociationCollection.h>
#include <edm4eic/Measurement2DCollection.h>
#include <edm4eic/RawTrackerHitCollection.h>
#include <edm4eic/TrackCollection.h>
#include <edm4eic/TrackParametersCollection.h>
#include <edm4eic/TrackSeedCollection.h>
#include <edm4eic/TrackerHitCollection.h>
#include <edm4eic/TrajectoryCollection.h>
#include <edm4hep/MCParticleCollection.h>
#include <edm4hep/SimTrackerHitCollection.h>
#include <podio/RelationRange.h>
#include <podio/detail/Link.h>
#include <cstddef>
#include <deque>
#include <memory>
#include <utility>
#include <vector>

#include "algorithms/tracking/ActsToTracks.h"

TEST_CASE("ActsToTracks truth weights are normalized to the hits with truth", "[ActsToTracks]") {
  edm4hep::MCParticleCollection particles;
  particles.create();
  particles.create();

  // Indices of the particles of the simulated hits, for each hit on the track
  std::vector<std::vector<std::size_t>> hits_on_track;
  std::vector<double> expected_weights; // for each associated particle
  SECTION("hits without truth are not counted") {
    hits_on_track    = {{0}, {0}, {0}, {1}, {}, {}};
    expected_weights = {0.75, 0.25};
  }
  SECTION("several simulated hits of one particle count once") {
    hits_on_track    = {{0, 0, 0}, {1}};
    expected_weights = {0.5, 0.5};
  }
  SECTION("a hit of several particles is shared equally") {
    hits_on_track    = {{0}, {0, 0, 1}, {}};
    expected_weights = {0.75, 0.25};
  }
  SECTION("a track without any truth is not associated") { hits_on_track = {{}, {}, {}}; }

  edm4hep::SimTrackerHitCollection sim_hits;
  edm4eic::RawTrackerHitCollection raw_hits;
  edm4eic::TrackerHitCollection hits;
  edm4eic::Measurement2DCollection measurements;
  edm4eic::MCRecoTrackerHitAssociationCollection raw_hit_assocs;

  auto track_container = std::make_shared<Acts::VectorTrackContainer>();
  auto state_container = std::make_shared<Acts::VectorMultiTrajectory>();
  ActsExamples::TrackContainer acts_tracks(track_container, state_container);
  acts_tracks.addColumn<unsigned int>("seed");

  auto surface = Acts::Surface::makeShared<Acts::PerigeeSurface>(Acts::Vector3::Zero());
  auto track   = acts_tracks.makeTrack();
  track.setReferenceSurface(surface);
  track.parameters()                     = Acts::BoundVector::Zero();
  track.parameters()[Acts::eBoundTheta]  = 1.0;
  track.parameters()[Acts::eBoundQOverP] = 1.0 / Acts::UnitConstants::GeV;
  track.covariance()                     = Acts::BoundMatrix::Identity();
  track.component<unsigned int>("seed")  = 0;

  for (std::size_t i = 0; i < hits_on_track.size(); ++i) {
    auto raw_hit = raw_hits.create();
    for (const auto particle : hits_on_track[i]) {
      auto sim_hit = sim_hits.create();
      sim_hit.setParticle(particles[particle]);
      auto assoc = raw_hit_assocs.create();
      assoc.setRawHit(raw_hit);
      assoc.setSimHit(sim_hit);
    }
    auto hit = hits.create();
    hit.setRawHit(raw_hit);
    measurements.create().addToHits(hit);

    auto state = track.appendTrackState(Acts::TrackStatePropMask::Calibrated);
    state.setReferenceSurface(surface);
    state.allocateCalibrated(2);
    state.chi2() = 1.F;
    state.typeFlags().setIsMeasurement();
    state.setUncalibratedSourceLink(Acts::SourceLink{ActsExamples::IndexSourceLink(
        Acts::GeometryIdentifier{}, static_cast<ActsExamples::Index>(i))});
  }

  const Acts::ConstVectorMultiTrajectory const_states(std::move(*state_container));
  const Acts::ConstVectorTrackContainer const_tracks(std::move(*track_container));

  edm4eic::TrackSeedCollection seeds;
  seeds.create();
  edm4eic::TrajectoryCollection trajectories;
  edm4eic::TrackParametersCollection parameters;
  edm4eic::TrackCollection tracks;
  edm4eic::MCRecoTrackParticleLinkCollection links;
  edm4eic::MCRecoTrackParticleAssociationCollection assocs;

  eicrecon::ActsToTracks algo("ActsToTracks");
  algo.init();
  algo.process({&measurements, &seeds, &const_states, &const_tracks, &raw_hit_assocs},
               {&trajectories, &parameters, &tracks, &links, &assocs});

  REQUIRE(tracks.size() == 1);
  REQUIRE(tracks[0].getMeasurements().size() == hits_on_track.size());
  REQUIRE(assocs.size() == expected_weights.size());
  REQUIRE(links.size() == expected_weights.size());
  for (std::size_t i = 0; i < expected_weights.size(); ++i) {
    CHECK(assocs[i].getRec() == tracks[0]);
    CHECK(assocs[i].getSim() == particles[i]);
    CHECK_THAT(assocs[i].getWeight(), Catch::Matchers::WithinAbs(expected_weights[i], 1e-6));
    CHECK(links[i].getFrom() == assocs[i].getRec());
    CHECK(links[i].getTo() == assocs[i].getSim());
    CHECK(links[i].getWeight() == assocs[i].getWeight());
  }
}
