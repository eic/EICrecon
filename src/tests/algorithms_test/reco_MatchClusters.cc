// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#include <catch2/catch_test_macros.hpp>
#include <edm4eic/ClusterCollection.h>
#include <edm4eic/MCRecoClusterParticleAssociationCollection.h>
#include <edm4eic/MCRecoParticleAssociationCollection.h>
#include <edm4eic/MCRecoParticleLinkCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4hep/MCParticleCollection.h>
#include <podio/RelationRange.h>
#include <podio/detail/Link.h>
#include <cstddef>
#include <deque>

#include "algorithms/reco/MatchClusters.h"

TEST_CASE("MatchClusters ignores associations without a particle when matching",
          "[MatchClusters]") {
  edm4hep::MCParticleCollection mcparts;
  mcparts.create();
  edm4eic::ReconstructedParticleCollection parts;
  parts.create();
  edm4eic::ClusterCollection clusters;
  clusters.create();

  // Most hits of the track are without truth
  edm4eic::MCRecoParticleAssociationCollection part_assocs;
  auto assoc = part_assocs.create();
  assoc.setRec(parts[0]);
  assoc.setSim(mcparts[0]);
  assoc.setWeight(0.25F);
  auto assoc_without_particle = part_assocs.create();
  assoc_without_particle.setRec(parts[0]);
  assoc_without_particle.setWeight(0.75F);

  edm4eic::MCRecoClusterParticleAssociationCollection cluster_assocs;
  auto cluster_assoc = cluster_assocs.create();
  cluster_assoc.setRec(clusters[0]);
  cluster_assoc.setSim(mcparts[0]);
  cluster_assoc.setWeight(1.F);

  edm4eic::ReconstructedParticleCollection parts_out;
  edm4eic::MCRecoParticleLinkCollection links_out;
  edm4eic::MCRecoParticleAssociationCollection assocs_out;
  eicrecon::MatchClusters algo("MatchClusters");
  algo.init();
  algo.process({&mcparts, &parts, &part_assocs, &clusters, &cluster_assocs},
               {&parts_out, &links_out, &assocs_out});

  // The cluster is matched, so there is no neutral particle
  REQUIRE(parts_out.size() == 1);
  REQUIRE(parts_out[0].getClusters().size() == 1);
  CHECK(parts_out[0].getClusters(0) == clusters[0]);

  // All associations are propagated
  REQUIRE(assocs_out.size() == 2);
  REQUIRE(links_out.size() == 2);
  for (std::size_t i = 0; i < assocs_out.size(); ++i) {
    CHECK(assocs_out[i].getSim() == part_assocs[i].getSim());
    CHECK(assocs_out[i].getWeight() == part_assocs[i].getWeight());
    CHECK(links_out[i].getTo() == assocs_out[i].getSim());
    CHECK(links_out[i].getWeight() == assocs_out[i].getWeight());
  }
}
