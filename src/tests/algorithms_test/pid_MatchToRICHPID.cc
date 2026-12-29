// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026, Wouter Deconinck

#include <algorithms/logger.h>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <edm4eic/CherenkovParticleIDCollection.h>
#include <edm4eic/CherenkovParticleIDHypothesis.h>
#include <edm4eic/MCRecoParticleAssociationCollection.h>
#include <edm4eic/MCRecoParticleLinkCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4eic/TrackPoint.h>
#include <edm4eic/TrackSegmentCollection.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/ParticleIDCollection.h>
#include <edm4hep/Vector3f.h>
#include <edm4hep/utils/vector_utils.h>
#include <podio/RelationRange.h>
#include <spdlog/common.h>
#include <cmath>
#include <deque>
#include <iterator>
#include <memory>
#include <utility>
#include <vector>

#include "algorithms/pid/MatchToRICHPID.h"
#include "algorithms/pid/MatchToRICHPIDConfig.h"
#include "services/particle/ParticleSvc.h"

using eicrecon::MatchToRICHPID;
using eicrecon::MatchToRICHPIDConfig;

namespace {

struct MatchResult {
  std::unique_ptr<edm4eic::ReconstructedParticleCollection> parts;
  std::unique_ptr<edm4hep::ParticleIDCollection> pids;
};

// Run `MatchToRICHPID` on one charged particle and one matching `CherenkovParticleID`
// with the given (unsigned PDG, weight) hypotheses, as IRT fills them
MatchResult run_match(float charge, const edm4hep::Vector3f& momentum,
                      const std::vector<std::pair<int, float>>& hypotheses) {
  MatchToRICHPID algo("test");
  algo.level(algorithms::LogLevel(spdlog::level::trace));
  algo.applyConfig(MatchToRICHPIDConfig{});
  algo.init();

  auto parts_in = std::make_unique<edm4eic::ReconstructedParticleCollection>();
  auto part_in  = parts_in->create();
  part_in.setMomentum(momentum);
  part_in.setEnergy(edm4hep::utils::magnitude(momentum));
  part_in.setCharge(charge);

  // track segment pointing along the particle momentum, used for proximity matching
  auto tracks = std::make_unique<edm4eic::TrackSegmentCollection>();
  auto track  = tracks->create();
  edm4eic::TrackPoint point{};
  point.momentum = momentum;
  track.addToPoints(point);

  auto cherenkov_pids = std::make_unique<edm4eic::CherenkovParticleIDCollection>();
  auto cherenkov_pid  = cherenkov_pids->create();
  cherenkov_pid.setChargedParticle(track);
  cherenkov_pid.setNpe(10);
  for (const auto& [pdg, weight] : hypotheses) {
    edm4eic::CherenkovParticleIDHypothesis hyp;
    hyp.PDG    = pdg;
    hyp.weight = weight;
    hyp.npe    = 10;
    cherenkov_pid.addToHypotheses(hyp);
  }

  edm4eic::MCRecoParticleLinkCollection links_in;
  MatchResult result{.parts = std::make_unique<edm4eic::ReconstructedParticleCollection>(),
                     .pids  = std::make_unique<edm4hep::ParticleIDCollection>()};
  edm4eic::MCRecoParticleLinkCollection links_out;
  auto assocs_out = std::make_unique<edm4eic::MCRecoParticleAssociationCollection>();
  algo.process({parts_in.get(), &links_in, cherenkov_pids.get()},
               {result.parts.get(), &links_out, assocs_out.get(), result.pids.get()});
  return result;
}

} // namespace

TEST_CASE("MatchToRICHPID sets the PDG, mass and energy of the best hypothesis",
          "[MatchToRICHPID]") {
  const auto& particleSvc = algorithms::ParticleSvc::instance();
  const edm4hep::Vector3f momentum{1.0 * edm4eic::unit::GeV, 0.5 * edm4eic::unit::GeV,
                                   10.0 * edm4eic::unit::GeV};
  const double p = edm4hep::utils::magnitude(momentum);

  // unsigned hypotheses, as from IrtCherenkovParticleID, in its `pdgList` order
  auto hypotheses = [](float w_e, float w_pi, float w_K, float w_p) {
    return std::vector<std::pair<int, float>>{{11, w_e}, {211, w_pi}, {321, w_K}, {2212, w_p}};
  };

  SECTION("negative pion") {
    auto result = run_match(-1., momentum, hypotheses(1., 5., 2., 0.));
    REQUIRE(result.parts->size() == 1);
    const auto part = (*result.parts)[0];
    CHECK(part.getPDG() == -211);
    CHECK_THAT(part.getMass(), Catch::Matchers::WithinRel(particleSvc.particle(211).mass, 1e-6));
    CHECK_THAT(part.getEnergy(),
               Catch::Matchers::WithinRel(std::hypot(p, particleSvc.particle(211).mass), 1e-6));
    CHECK(part.getGoodnessOfPID() == 1);
    CHECK(part.getParticleIDs().size() == 4);
    REQUIRE(part.getParticleIDUsed().isAvailable());
    CHECK(part.getParticleIDUsed().getPDG() == 211);
    CHECK(part.getParticleIDUsed().getLikelihood() == 5.);
  }

  SECTION("electron is signed opposite to its charge") {
    auto result     = run_match(-1., momentum, hypotheses(7., 5., 2., 0.));
    const auto part = (*result.parts)[0];
    CHECK(part.getPDG() == 11);
    CHECK_THAT(part.getMass(), Catch::Matchers::WithinRel(particleSvc.particle(11).mass, 1e-6));
    REQUIRE(part.getParticleIDUsed().isAvailable());
    CHECK(part.getParticleIDUsed().getPDG() == 11);
  }

  SECTION("positron") {
    auto result     = run_match(+1., momentum, hypotheses(7., 5., 2., 0.));
    const auto part = (*result.parts)[0];
    CHECK(part.getPDG() == -11);
  }

  SECTION("positive kaon") {
    auto result     = run_match(+1., momentum, hypotheses(1., 2., 6., 3.));
    const auto part = (*result.parts)[0];
    CHECK(part.getPDG() == 321);
    CHECK_THAT(part.getMass(), Catch::Matchers::WithinRel(particleSvc.particle(321).mass, 1e-6));
    CHECK_THAT(part.getEnergy(),
               Catch::Matchers::WithinRel(std::hypot(p, particleSvc.particle(321).mass), 1e-6));
  }

  SECTION("no likelihood information gives no PID decision") {
    // IRT weights are all zero when no photon is compatible with any hypothesis
    auto result     = run_match(-1., momentum, hypotheses(0., 0., 0., 0.));
    const auto part = (*result.parts)[0];
    CHECK(part.getPDG() == 0);
    CHECK(part.getMass() == 0.);
    CHECK_THAT(part.getEnergy(), Catch::Matchers::WithinRel(p, 1e-6));
    CHECK(part.getGoodnessOfPID() == 0);
    CHECK(part.getParticleIDs().size() == 4);
    CHECK_FALSE(part.getParticleIDUsed().isAvailable());
  }
}
