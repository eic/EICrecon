// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026, ePIC Collaboration

#include <algorithms/logger.h>
#include <catch2/catch_test_macros.hpp>
#include <edm4eic/ClusterCollection.h>
#include <edm4eic/MCRecoClusterParticleAssociationCollection.h>
#include <edm4eic/MCRecoClusterParticleLinkCollection.h>
#include <edm4hep/MCParticleCollection.h>
#include <edm4hep/Vector3f.h>
#include <podio/detail/Link.h>
#include <podio/detail/LinkCollectionImpl.h>
#include <deque>
#include <memory>

#include "algorithms/calorimetry/TruthEnergyPositionClusterMerger.h"

TEST_CASE("TruthEnergyPositionClusterMerger matches clusters by the particle with the largest "
          "weight",
          "[TruthEnergyPositionClusterMerger]") {
  eicrecon::TruthEnergyPositionClusterMerger algo("TruthEnergyPositionClusterMerger");
  algo.level(algorithms::LogLevel::kDebug);
  algo.init();

  edm4hep::MCParticleCollection mcparticles;
  auto mc_minor = mcparticles.create();
  auto mc_main  = mcparticles.create();

  edm4eic::ClusterCollection energy_clusters;
  auto ec = energy_clusters.create();
  ec.setEnergy(10.0);
  ec.setPosition({200.0, 0.0, 1000.0});

  edm4eic::ClusterCollection position_clusters;
  auto pc = position_clusters.create();
  pc.setEnergy(9.5);
  pc.setPosition({100.0, 0.0, 1000.0});

  edm4eic::MCRecoClusterParticleAssociationCollection energy_assocs;
  edm4eic::MCRecoClusterParticleAssociationCollection position_assocs;
  const auto associate = [](auto& assocs, const auto& cluster, const auto& particle, float weight) {
    auto assoc = assocs.create();
    assoc.setRec(cluster);
    assoc.setSim(particle);
    assoc.setWeight(weight);
  };

  // associations are ordered by particle, so a small contribution can come first
  SECTION("small contribution first for the energy cluster") {
    associate(energy_assocs, ec, mc_minor, 0.001);
    associate(energy_assocs, ec, mc_main, 0.999);
    associate(position_assocs, pc, mc_main, 1.0);
  }
  SECTION("small contribution first for the position cluster") {
    associate(energy_assocs, ec, mc_main, 1.0);
    associate(position_assocs, pc, mc_minor, 0.001);
    associate(position_assocs, pc, mc_main, 0.999);
  }

  auto merged_clusters = std::make_unique<edm4eic::ClusterCollection>();
  auto merged_links    = std::make_unique<edm4eic::MCRecoClusterParticleLinkCollection>();
  auto merged_assocs   = std::make_unique<edm4eic::MCRecoClusterParticleAssociationCollection>();
  algo.process(
      {&mcparticles, &energy_clusters, &energy_assocs, &position_clusters, &position_assocs},
      {merged_clusters.get(), merged_links.get(), merged_assocs.get()});

  // one cluster, with the energy of the energy cluster and the position of the position cluster
  REQUIRE(merged_clusters->size() == 1);
  REQUIRE((*merged_clusters)[0].getEnergy() == ec.getEnergy());
  REQUIRE((*merged_clusters)[0].getPosition() == pc.getPosition());

  // associated with the main particle only
  REQUIRE(merged_links->size() == 1);
  REQUIRE((*merged_links)[0].getFrom() == (*merged_clusters)[0]);
  REQUIRE((*merged_links)[0].getTo() == mc_main);
  REQUIRE((*merged_links)[0].getWeight() == 1.0);
  REQUIRE(merged_assocs->size() == 1);
  REQUIRE((*merged_assocs)[0].getRec() == (*merged_clusters)[0]);
  REQUIRE((*merged_assocs)[0].getSim() == mc_main);
  REQUIRE((*merged_assocs)[0].getWeight() == 1.0);
}
