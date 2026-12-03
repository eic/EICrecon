// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#include <algorithms/logger.h>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <edm4eic/JetCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4hep/EventHeaderCollection.h>
#include <edm4hep/Vector3f.h>
#include <fastjet/PseudoJet.hh>
#include <podio/RelationRange.h>
#include <cstddef>
#include <numbers>
#include <string>
#include <vector>

#include "algorithms/reco/CentauroGhosts.h"
#include "algorithms/reco/JetReconstruction.h"
#include "algorithms/reco/JetReconstructionConfig.h"

using eicrecon::JetReconstruction;
using eicrecon::JetReconstructionConfig;
namespace cg = eicrecon::centauro_ghosts;

namespace {

// Breit-frame particles: one narrow jet near the virtual-photon axis (etabar ~ 0.3)
// and one at etabar ~ 1.2, well separated (distance > R = 0.8 in the etabar plane).
void fill_breit_particles(edm4eic::ReconstructedParticleCollection& parts) {
  const std::vector<std::vector<double>> particles = {
      // etabar, phi, |p|
      {0.30, 0.50, 6.0}, {0.35, 0.60, 3.0}, {0.25, 0.40, 2.0},
      {1.20, 2.80, 4.0}, {1.25, 2.90, 2.0}, {1.15, 2.70, 1.5},
  };
  for (const auto& p : particles) {
    const auto v = cg::from_etabar(p[0], p[1], p[2]);
    auto part    = parts.create();
    part.setMomentum(edm4hep::Vector3f(v.px(), v.py(), v.pz()));
    part.setEnergy(v.E());
  }
}

JetReconstructionConfig centauro_config() {
  JetReconstructionConfig cfg;
  cfg.rJet           = 0.8;
  cfg.jetAlgo        = "plugin_algorithm";
  cfg.jetContribAlgo = "Centauro";
  cfg.areaType       = "centauro_active_area";
  cfg.ghostArea      = 0.04;
  cfg.ghostMaxEtaBar = 3.6;
  return cfg;
}

} // namespace

TEST_CASE("Centauro etabar-plane ghosts tile the disc", "[JetReconstruction][Centauro]") {
  const double ebmax     = 3.6;
  const double area      = 0.04;
  const double disc_area = std::numbers::pi * ebmax * ebmax;
  REQUIRE_THAT(cg::expected_n_ghosts(ebmax, area) * area,
               Catch::Matchers::WithinRel(disc_area, 1e-12));

  // the number of ghosts fluctuates with the random lattice offset, but the
  // average over offsets is the disc area
  double sum_area   = 0.;
  const int n_seeds = 200;
  for (int seed = 1; seed <= n_seeds; ++seed) {
    const auto ghosts = cg::make_ghosts(ebmax, area, seed);
    REQUIRE_THAT(static_cast<double>(ghosts.size()) * area,
                 Catch::Matchers::WithinRel(disc_area, 0.03));
    for (const auto& g : ghosts) {
      REQUIRE(g.user_index() == -1);
      REQUIRE(cg::etabar(g) < ebmax);
    }
    sum_area += static_cast<double>(ghosts.size()) * area;
  }
  REQUIRE_THAT(sum_area / n_seeds, Catch::Matchers::WithinRel(disc_area, 0.003));

  // deterministic for a given seed, different for another seed
  const auto ghosts = cg::make_ghosts(ebmax, area, 12345);
  const auto same   = cg::make_ghosts(ebmax, area, 12345);
  const auto other  = cg::make_ghosts(ebmax, area, 54321);
  REQUIRE(same.size() == ghosts.size());
  REQUIRE(same[0].px() == ghosts[0].px());
  REQUIRE(same[0].py() == ghosts[0].py());
  REQUIRE(other[0].px() != ghosts[0].px());

  // round trip etabar -> four-vector -> etabar
  REQUIRE_THAT(cg::etabar(cg::from_etabar(1.7, 0.2, 5.0)), Catch::Matchers::WithinRel(1.7, 1e-12));
}

TEST_CASE("JetReconstruction with centauro_active_area", "[JetReconstruction][Centauro]") {
  edm4hep::EventHeaderCollection headers;
  headers.create(1, 0);
  edm4eic::ReconstructedParticleCollection parts;
  fill_breit_particles(parts);

  JetReconstruction<edm4eic::ReconstructedParticle> algo("CentauroJetsTest");
  algo.level(algorithms::LogLevel::kDebug);
  algo.applyConfig(centauro_config());
  algo.init();

  edm4eic::JetCollection jets;
  algo.process({&headers, &parts}, {&jets});

  // same clustering without area
  JetReconstruction<edm4eic::ReconstructedParticle> algo_ref("CentauroJetsTestRef");
  auto cfg_ref      = centauro_config();
  cfg_ref.areaType  = "active_area";
  cfg_ref.ghostArea = 0.25; // coarse (y, phi) grid: only the hard jets are compared
  algo_ref.applyConfig(cfg_ref);
  algo_ref.init();
  edm4eic::JetCollection jets_ref;
  algo_ref.process({&headers, &parts}, {&jets_ref});

  REQUIRE(jets.size() == 2);
  REQUIRE(jets_ref.size() == jets.size());

  std::size_t n_constituents = 0;
  for (std::size_t i = 0; i < jets.size(); ++i) {
    // ghosts must not appear as constituents and must not change the hard jets
    REQUIRE(jets[i].getConstituents().size() == jets_ref[i].getConstituents().size());
    REQUIRE_THAT(static_cast<double>(jets[i].getEnergy()),
                 Catch::Matchers::WithinRel(static_cast<double>(jets_ref[i].getEnergy()), 1e-6));
    n_constituents += jets[i].getConstituents().size();

    // area in the etabar plane: positive and of order pi R^2 = 2.01
    REQUIRE(jets[i].getArea() > 0.5);
    REQUIRE(jets[i].getArea() < 4.0);
  }
  REQUIRE(n_constituents == parts.size());

  // reproducible: same event header, same areas
  edm4eic::JetCollection jets_again;
  algo.process({&headers, &parts}, {&jets_again});
  REQUIRE(jets_again.size() == jets.size());
  for (std::size_t i = 0; i < jets.size(); ++i) {
    REQUIRE(jets_again[i].getArea() == jets[i].getArea());
  }
}

TEST_CASE("centauro_active_area requires the Centauro plugin", "[JetReconstruction][Centauro]") {
  JetReconstruction<edm4eic::ReconstructedParticle> algo("AntiKtWithCentauroArea");
  JetReconstructionConfig cfg;
  cfg.areaType = "centauro_active_area"; // with default anti-kT
  algo.applyConfig(cfg);
  REQUIRE_THROWS(algo.init());
}
