// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026, ePIC Collaboration

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <edm4eic/ClusterCollection.h>
#include <edm4eic/MCRecoClusterParticleAssociationCollection.h>
#include <edm4eic/MCRecoClusterParticleLinkCollection.h>
#include <edm4hep/MCParticleCollection.h>
#include <podio/LinkNavigator.h>
#include <deque>
#include <gsl/pointers>
#include <optional>
#include <utility>
#include <vector>

#include "algorithms/interfaces/LinkTruthUtils.h"

using namespace eicrecon;

TEST_CASE("The truth particle with the largest weight is found", "[LinkTruthUtils]") {
  edm4hep::MCParticleCollection particles;
  for (int i = 0; i < 3; ++i) {
    particles.create();
  }
  edm4eic::ClusterCollection clusters;
  auto cluster = clusters.create();
  auto other   = clusters.create();
  auto alone   = clusters.create();

  edm4eic::MCRecoClusterParticleLinkCollection links;
  edm4eic::MCRecoClusterParticleAssociationCollection assocs;
  const auto add = [&](const auto& clus, int particle, float weight) {
    truth::addWeightedRelation(clus, particles[particle], weight, gsl::not_null{&links},
                               gsl::not_null{&assocs});
  };

  // {weights of particles 0, 1, 2}, expected particle
  using Case                 = std::pair<std::vector<float>, int>;
  const auto [weights, best] = GENERATE(Case{{0.001F, 0.9F, 0.099F}, 1}, // a small one is first
                                        Case{{0.4F, 0.4F, 0.2F}, 0},     // the first of equal ones
                                        Case{{0.F, 0.F, 0.F}, 0});
  add(other, 2, 1.F);
  for (int i = 0; i < 3; ++i) {
    add(cluster, i, weights[i]);
  }

  const auto assoc = truth::bestAssociation(&assocs, cluster);
  REQUIRE(assoc.has_value());
  REQUIRE(assoc->getSim() == particles[best]);

  const truth::EventLinkNavigator<edm4eic::MCRecoClusterParticleLinkCollection> navigator(&links);
  const auto linked = truth::bestLinked(navigator.linked(cluster));
  REQUIRE(linked.has_value());
  REQUIRE(linked->o == particles[best]);
  REQUIRE(linked->weight == weights[best]);

  // nothing is found without an association or without a collection
  REQUIRE_FALSE(truth::bestAssociation(&assocs, alone).has_value());
  REQUIRE_FALSE(truth::bestLinked(navigator.linked(alone)).has_value());
  const edm4eic::MCRecoClusterParticleAssociationCollection* missing = nullptr;
  REQUIRE_FALSE(truth::bestAssociation(missing, cluster).has_value());
}
