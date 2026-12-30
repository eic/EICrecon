// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#include <algorithms/logger.h>
#include <catch2/catch_test_macros.hpp>
#include <edm4eic/HadronicFinalStateCollection.h>
#include <edm4eic/InclusiveKinematicsCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4hep/MCParticleCollection.h>
#include <edm4hep/Vector3d.h>
#include <edm4hep/Vector3f.h>
#include <cmath>
#include <memory>

#include "algorithms/reco/InclusiveKinematicsESigma.h"

namespace {

struct Event {
  edm4hep::MCParticleCollection beam_electrons;
  edm4hep::MCParticleCollection beam_hadrons;
  edm4eic::ReconstructedParticleCollection escat;
  edm4eic::HadronicFinalStateCollection hfs;

  Event() {
    // 18 GeV electrons on 275 GeV protons, with -25 mrad crossing angle
    auto ei = beam_electrons.create();
    ei.setPDG(11);
    ei.setMomentum({0., 0., -18.});
    ei.setMass(0.000510998928);
    auto pi = beam_hadrons.create();
    pi.setPDG(2212);
    pi.setMomentum({275. * std::sin(-0.025), 0., 275. * std::cos(-0.025)});
    pi.setMass(0.93827);
  }

  void add_scattered_electron(float px, float py, float pz, float E) {
    auto e = escat.create();
    e.setMomentum({px, py, pz});
    e.setEnergy(E);
    e.setCharge(-1);
  }

  void add_hadronic_final_state(float sigma) {
    auto h = hfs.create();
    h.setSigma(sigma);
  }

  std::unique_ptr<edm4eic::InclusiveKinematicsCollection> run() const {
    auto kin = std::make_unique<edm4eic::InclusiveKinematicsCollection>();
    eicrecon::InclusiveKinematicsESigma algo("InclusiveKinematicsESigma");
    algo.level(algorithms::LogLevel::kDebug);
    algo.init();
    algo.process({&beam_electrons, &beam_hadrons, &escat, &hfs}, {kin.get()});
    return kin;
  }
};

} // namespace

TEST_CASE("eSigma method: physical event", "[InclusiveKinematicsESigma]") {
  Event event;
  // sigma_e = 25.2 GeV; sigma_h chosen such that sigma_tot ~ 2 E_e = 36 GeV
  event.add_scattered_electron(5., 3., -12., std::sqrt(25. + 9. + 144.));
  event.add_hadronic_final_state(10.8);
  const auto kin = event.run();
  REQUIRE(kin->size() == 1);
  const auto& k = (*kin)[0];
  CHECK(std::isfinite(k.getW()));
  CHECK(k.getX() > 0);
  CHECK(k.getX() < 1);
  CHECK(k.getY() > 0);
  CHECK(k.getY() < 1);
}

TEST_CASE("eSigma method: y >= 1 from E - pz deficit is skipped", "[InclusiveKinematicsESigma]") {
  // sigma_e ~ 1.6 GeV and sigma_h = 10 GeV, so sigma_tot ~ 11.6 GeV << 2 E_e = 36 GeV:
  // y_e ~ 0.96 and x_sigma ~ 0.004 are both in (0,1), but
  // y_esigma = 2 E_e sigma_h / sigma_tot^2 ~ 2.7
  Event event;
  event.add_scattered_electron(3., 0., 2., std::sqrt(9. + 4.));
  event.add_hadronic_final_state(10.);
  const auto kin = event.run();
  CHECK(kin->empty());
}
