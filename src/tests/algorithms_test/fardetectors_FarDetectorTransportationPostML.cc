// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Simon Gardner, Wouter Deconinck

#include <algorithms/logger.h>
#include <catch2/catch_test_macros.hpp>
#include <edm4eic/MCRecoParticleAssociationCollection.h>
#include <edm4eic/MCRecoParticleLinkCollection.h>
#include <edm4eic/MCRecoTrackParticleAssociationCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4eic/TensorCollection.h>
#include <edm4eic/TrackCollection.h>
#include <edm4hep/MCParticleCollection.h>
#include <podio/ObjectID.h>
#include <podio/RelationRange.h>
#include <cstddef>
#include <deque>
#include <initializer_list>
#include <stdexcept>

#include "algorithms/fardetectors/FarDetectorTransportationPostML.h"

TEST_CASE("Far detector particles are related to their tracks",
          "[FarDetectorTransportationPostML]") {
  eicrecon::FarDetectorTransportationPostML algo("FarDetectorTransportationPostML");
  algo.level(algorithms::LogLevel::kDebug);
  algo.init();

  // Two predictions of (px, py, pz) / E_beam
  edm4eic::TensorCollection tensors;
  auto tensor = tensors.create();
  tensor.setElementType(1); // float
  tensor.addToShape(2);
  tensor.addToShape(3);
  for (const float value : {0.F, 0.F, -0.5F, 0.01F, 0.F, -0.7F}) {
    tensor.addToFloatData(value);
  }

  // Far detector tracks do not have a trajectory
  edm4eic::TrackCollection tracks;
  tracks.create();
  tracks.create();

  // Only the second track is associated with an MCParticle
  edm4hep::MCParticleCollection mcparts;
  auto mcpart = mcparts.create();
  edm4eic::MCRecoTrackParticleAssociationCollection track_assocs;
  auto track_assoc = track_assocs.create();
  track_assoc.setRec(tracks[1]);
  track_assoc.setSim(mcpart);
  track_assoc.setWeight(1.0);

  edm4eic::ReconstructedParticleCollection particles;
  edm4eic::MCRecoParticleLinkCollection links;
  edm4eic::MCRecoParticleAssociationCollection assocs;

  SECTION("with associations") {
    algo.process({&tensors, &tracks, &track_assocs, nullptr}, {&particles, &links, &assocs});
    REQUIRE(assocs.size() == 1);
    CHECK(assocs[0].getRec() == particles[1]);
    CHECK(links.size() == 1);
  }

  SECTION("without associations") {
    algo.process({&tensors, &tracks, nullptr, nullptr}, {&particles, &links, &assocs});
    CHECK(assocs.empty());
    CHECK(links.empty());
  }

  SECTION("track and prediction count mismatch") {
    tracks.create();
    CHECK_THROWS_AS(
        algo.process({&tensors, &tracks, nullptr, nullptr}, {&particles, &links, &assocs}),
        std::runtime_error);
    return;
  }

  REQUIRE(particles.size() == 2);
  for (std::size_t i = 0; i < particles.size(); ++i) {
    REQUIRE(particles[i].getTracks().size() == 1);
    CHECK(particles[i].getTracks()[0].getObjectID() == tracks[i].getObjectID());
  }
}
