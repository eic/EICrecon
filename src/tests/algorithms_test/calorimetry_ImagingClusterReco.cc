// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026, ePIC Collaboration

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <edm4eic/CalorimeterHitCollection.h>
#include <edm4eic/ClusterCollection.h>
#include <edm4eic/MCRecoCalorimeterHitAssociationCollection.h>
#include <edm4eic/MCRecoCalorimeterHitLinkCollection.h>
#include <edm4eic/MCRecoClusterParticleAssociationCollection.h>
#include <edm4eic/MCRecoClusterParticleLinkCollection.h>
#include <edm4eic/ProtoClusterCollection.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/CaloHitContributionCollection.h>
#include <edm4hep/MCParticleCollection.h>
#include <edm4hep/RawCalorimeterHitCollection.h>
#include <edm4hep/SimCalorimeterHitCollection.h>
#include <edm4hep/Vector3f.h>
#include <podio/detail/Link.h>
#include <podio/detail/LinkCollectionImpl.h>
#include <cstddef>
#include <deque>
#include <memory>
#include <vector>

#include "algorithms/calorimetry/ImagingClusterReco.h"
#include "algorithms/calorimetry/ImagingClusterRecoConfig.h"

TEST_CASE("the imaging cluster truth weights are shares of the contributed energy",
          "[ImagingClusterReco]") {
  eicrecon::ImagingClusterReco algo("ImagingClusterReco");
  algo.applyConfig(eicrecon::ImagingClusterRecoConfig{});
  algo.init();

  // without contributed energy the links are kept, with zero weights
  const bool has_energy = GENERATE(true, false);
  const float scale     = has_energy ? 1.F : 0.F;

  edm4hep::MCParticleCollection particles;
  const auto particle1 = particles.create();
  const auto particle2 = particles.create();

  edm4hep::RawCalorimeterHitCollection rawhits;
  edm4eic::CalorimeterHitCollection hits;
  edm4hep::CaloHitContributionCollection contribs;
  edm4hep::SimCalorimeterHitCollection simhits;
  edm4eic::MCRecoCalorimeterHitLinkCollection hitlinks;
  edm4eic::MCRecoCalorimeterHitAssociationCollection hitassocs;
  edm4eic::ProtoClusterCollection protoclusters;
  auto protocluster = protoclusters.create();

  // two hits in two layers: 60 MeV contributed by particle 1, 40 MeV by particle 2
  const std::vector<std::vector<float>> contributed{{0.03F, 0.04F}, {0.03F}};
  for (std::size_t i = 0; i < contributed.size(); ++i) {
    auto rawhit = rawhits.create();

    auto hit = hits.create();
    hit.setCellID(i);
    hit.setLayer(static_cast<int>(i) + 1);
    hit.setEnergy(0.05 * edm4eic::unit::GeV);
    hit.setPosition(edm4hep::Vector3f(static_cast<float>(800 + 20 * i), 0.F, 100.F));
    hit.setRawHit(rawhit);
    protocluster.addToHits(hit);
    protocluster.addToWeights(1.F);

    // the sim hit has less energy than its contributions, which must not change the weights
    auto simhit = simhits.create();
    simhit.setCellID(i);
    simhit.setEnergy(0.01 * edm4eic::unit::GeV);
    for (std::size_t j = 0; j < contributed[i].size(); ++j) {
      auto contrib = contribs.create();
      contrib.setEnergy(scale * contributed[i][j] * edm4eic::unit::GeV);
      contrib.setParticle(j == 0 ? particle1 : particle2);
      simhit.addToContributions(contrib);
    }

    auto hitlink = hitlinks.create();
    hitlink.setFrom(rawhit);
    hitlink.setTo(simhit);
    hitlink.setWeight(1.F);
    auto hitassoc = hitassocs.create();
    hitassoc.setRawHit(rawhit);
    hitassoc.setSimHit(simhit);
    hitassoc.setWeight(1.F);
  }

  auto clusters = std::make_unique<edm4eic::ClusterCollection>();
  auto links    = std::make_unique<edm4eic::MCRecoClusterParticleLinkCollection>();
  auto assocs   = std::make_unique<edm4eic::MCRecoClusterParticleAssociationCollection>();
  auto layers   = std::make_unique<edm4eic::ClusterCollection>();
  algo.process({&protoclusters, &hitlinks, &hitassocs},
               {clusters.get(), links.get(), assocs.get(), layers.get()});

  REQUIRE(clusters->size() == 1);
  REQUIRE(layers->size() == 2);
  REQUIRE(links->size() == 2);
  REQUIRE(assocs->size() == 2);

  const std::vector<double> weights{0.6 * scale, 0.4 * scale};
  for (std::size_t i = 0; i < weights.size(); ++i) {
    REQUIRE((*links)[i].getFrom() == (*clusters)[0]);
    REQUIRE((*links)[i].getTo() == particles[i]);
    REQUIRE_THAT((*links)[i].getWeight(), Catch::Matchers::WithinAbs(weights[i], 1e-6));
    REQUIRE((*assocs)[i].getRec() == (*clusters)[0]);
    REQUIRE((*assocs)[i].getSim() == particles[i]);
    REQUIRE_THAT((*assocs)[i].getWeight(), Catch::Matchers::WithinAbs(weights[i], 1e-6));
  }
}
