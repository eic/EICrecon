// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Chun Yuen Tsang, Minho Kim

#include <DD4hep/Detector.h>
#include <DD4hep/IDDescriptor.h>
#include <DD4hep/Readout.h>
#include <algorithms/geo.h>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <edm4eic/CalorimeterHitCollection.h>
#include <edm4eic/MCRecoCalorimeterHitAssociationCollection.h>
#include <edm4eic/MCRecoCalorimeterHitLinkCollection.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/RawCalorimeterHitCollection.h>
#include <edm4hep/SimCalorimeterHitCollection.h>
#include <edm4hep/Vector3f.h>
#include <podio/detail/Link.h>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <gsl/pointers>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "algorithms/calorimetry/CalorimeterCALOROCRecoLRMerger.h"
#include "algorithms/calorimetry/CalorimeterCALOROCRecoLRMergerConfig.h"

namespace {

// Helper: a single-sided hit as produced by CalorimeterCALOROCReco
edm4eic::MutableCalorimeterHit make_side_hit(edm4eic::CalorimeterHitCollection& recColl,
                                             edm4hep::RawCalorimeterHitCollection& rawColl,
                                             uint64_t cellID, float energy, float time,
                                             int32_t amplitude) {
  auto raw = rawColl.create();
  raw.setCellID(cellID);
  raw.setAmplitude(amplitude);
  raw.setTimeStamp(static_cast<int32_t>(time));

  auto hit = recColl.create();
  hit.setCellID(cellID);
  hit.setEnergy(energy);
  hit.setTime(time);
  hit.setPosition({1.F, 2.F, 0.F});
  hit.setDimension({3.F, 4.F, 5.F});
  hit.setSector(6);
  hit.setLayer(7);
  hit.setRawHit(raw);
  return hit;
}

// Helper: a sim hit behind a single-sided hit
edm4hep::MutableSimCalorimeterHit make_sim_hit(edm4hep::SimCalorimeterHitCollection& hitColl,
                                               uint64_t cellID, float z, float energy) {
  auto hit = hitColl.create();
  hit.setCellID(cellID);
  hit.setEnergy(energy);
  hit.setPosition({0.F, 0.F, z});
  return hit;
}

// Helper: link the raw hit of a single-sided hit to a sim hit, as done by CalorimeterCALOROCReco
void add_link(edm4eic::MCRecoCalorimeterHitLinkCollection& links,
              const edm4eic::CalorimeterHit& hit, const edm4hep::SimCalorimeterHit& sim,
              float weight = 1.F) {
  auto link = links.create();
  link.setFrom(hit.getRawHit());
  link.setTo(sim);
  link.setWeight(weight);
}

eicrecon::CalorimeterCALOROCRecoLRMergerConfig make_cfg() {
  eicrecon::CalorimeterCALOROCRecoLRMergerConfig cfg;
  cfg.readout        = "MockCALOROCHits";
  cfg.localDetFields = {"system"};
  cfg.useNpeHitPos   = false;
  cfg.attenuationReferencePositionNamePos =
      "MockCALOROC_RefPosP"; // "1000.0" in dd4hep units = 10000 mm
  cfg.attenuationReferencePositionNameNeg = "MockCALOROC_RefPosN"; // -10000 mm
  return cfg;
}

uint64_t make_cell_id(int system = 4) {
  auto detector = algorithms::GeoSvc::instance().detector();
  auto id_desc  = detector->readout("MockCALOROCHits").idSpec();
  return id_desc.encode({{"system", system}, {"layer", 0}, {"sector", 0}, {"x", 0}, {"y", 0}});
}

// Everything a test needs for the inputs/outputs
struct Event {
  edm4eic::CalorimeterHitCollection recP, recN;
  edm4hep::RawCalorimeterHitCollection rawP, rawN;
  edm4hep::SimCalorimeterHitCollection sim;
  edm4eic::MCRecoCalorimeterHitLinkCollection linksP, linksN;

  std::unique_ptr<edm4eic::CalorimeterHitCollection> recohits =
      std::make_unique<edm4eic::CalorimeterHitCollection>();
  std::unique_ptr<edm4hep::RawCalorimeterHitCollection> rawhits =
      std::make_unique<edm4hep::RawCalorimeterHitCollection>();
  edm4eic::MCRecoCalorimeterHitLinkCollection links;
  edm4eic::MCRecoCalorimeterHitAssociationCollection assocs;

  void run(eicrecon::CalorimeterCALOROCRecoLRMerger& algo) {
    algo.process({&recP, &recN, &linksP, &linksN},
                 {recohits.get(), rawhits.get(), &links, &assocs});
  }
};

} // namespace

TEST_CASE("CalorimeterCALOROCRecoLRMerger: z-position from timing difference",
          "[CalorimeterCALOROCRecoLRMerger][ZPosition]") {

  eicrecon::CalorimeterCALOROCRecoLRMerger algo("CALOROCCombinerZPos");
  auto cfg         = make_cfg();
  double expectedZ = 25.0 * edm4eic::unit::mm;
  SECTION("Default offset and slope") {}
  SECTION("Configured coefficients are in ascending power order") {
    cfg.lightSpeedParameters = {-5.0 * edm4eic::unit::mm,
                                2.0 * edm4eic::unit::mm / edm4eic::unit::ns};
    expectedZ                = 45.0 * edm4eic::unit::mm;
  }
  algo.applyConfig(cfg);
  algo.init();

  const uint64_t cellID = make_cell_id();

  // tP = -12.5 ns, tN = 12.5 ns -> dt = 25 ns
  Event ev;
  make_side_hit(ev.recP, ev.rawP, cellID, 10.F, -12.5F, 100);
  make_side_hit(ev.recN, ev.rawN, cellID, 10.F, 12.5F, 200);
  ev.run(algo);

  REQUIRE(ev.recohits->size() == 1);
  const auto hit = (*ev.recohits)[0];
  REQUIRE_THAT(hit.getPosition().z,
               Catch::Matchers::WithinAbs(expectedZ, 1e-4 * edm4eic::unit::mm));
  REQUIRE(hit.getEnergy() == 10.F * edm4eic::unit::GeV);
  // x, y, dimension, sector and layer are inherited from the single-sided hit
  REQUIRE_THAT(hit.getPosition().x, Catch::Matchers::WithinAbs(1.0, 1e-4));
  REQUIRE_THAT(hit.getPosition().y, Catch::Matchers::WithinAbs(2.0, 1e-4));
  REQUIRE_THAT(hit.getDimension().x, Catch::Matchers::WithinAbs(3.0, 1e-4));
  REQUIRE(hit.getSector() == 6);
  REQUIRE(hit.getLayer() == 7);
}

TEST_CASE("CalorimeterCALOROCRecoLRMerger: z-position is bounded by the readout end positions",
          "[CalorimeterCALOROCRecoLRMerger][ZPosition]") {

  eicrecon::CalorimeterCALOROCRecoLRMerger algo("CALOROCCombinerZBound");
  algo.applyConfig(make_cfg());
  algo.init();

  const uint64_t cellID = make_cell_id();

  // dt = 50000 ns -> z = 50000 mm, outside of [-10000, 10000]
  Event ev;
  make_side_hit(ev.recP, ev.rawP, cellID, 10.F, 0.F, 100);
  make_side_hit(ev.recN, ev.rawN, cellID, 10.F, 50000.F, 200);
  ev.run(algo);

  REQUIRE(ev.recohits->size() == 1);
  REQUIRE_THAT((*ev.recohits)[0].getPosition().z, Catch::Matchers::WithinAbs(10000.0, 1e-4));
}

TEST_CASE("CalorimeterCALOROCRecoLRMerger: invalid configuration fails initialization",
          "[CalorimeterCALOROCRecoLRMerger][Config]") {
  auto cfg = make_cfg();
  SECTION("Missing readout") { cfg.readout.clear(); }
  SECTION("Missing reference position") { cfg.attenuationReferencePositionNamePos.clear(); }
  SECTION("Missing attenuation coefficients") { cfg.attenuationParameters.clear(); }
  SECTION("Missing timing coefficients") { cfg.lightSpeedParameters.clear(); }

  eicrecon::CalorimeterCALOROCRecoLRMerger algo("CALOROCCombinerConfig");
  algo.applyConfig(cfg);
  REQUIRE_THROWS_AS(algo.init(), std::runtime_error);
}

TEST_CASE("CalorimeterCALOROCRecoLRMerger: z-position read from the linked sim hits",
          "[CalorimeterCALOROCRecoLRMerger][ZPosition]") {

  auto cfg         = make_cfg();
  cfg.useNpeHitPos = true;
  eicrecon::CalorimeterCALOROCRecoLRMerger algo("CALOROCCombinerNpePos");
  algo.applyConfig(cfg);
  algo.init();

  const uint64_t cellID = make_cell_id();

  Event ev;
  const auto recP = make_side_hit(ev.recP, ev.rawP, cellID, 10.F, -12.5F, 100);
  make_side_hit(ev.recN, ev.rawN, cellID, 10.F, 12.5F, 200);
  // weighted mean z of the P-side sim hits, used instead of the timing
  add_link(ev.linksP, recP, make_sim_hit(ev.sim, cellID, 42.F, 60.F), 0.75F);
  add_link(ev.linksP, recP, make_sim_hit(ev.sim, cellID, 10.F, 20.F), 0.25F);
  ev.run(algo);

  REQUIRE(ev.recohits->size() == 1);
  REQUIRE_THAT((*ev.recohits)[0].getPosition().z,
               Catch::Matchers::WithinAbs(0.75 * 42.0 + 0.25 * 10.0, 1e-4));
}

TEST_CASE("CalorimeterCALOROCRecoLRMerger: hits without truth links are kept",
          "[CalorimeterCALOROCRecoLRMerger][ZPosition]") {

  auto cfg         = make_cfg();
  cfg.useNpeHitPos = GENERATE(false, true);
  eicrecon::CalorimeterCALOROCRecoLRMerger algo("CALOROCCombinerNoLinks");
  algo.applyConfig(cfg);
  algo.init();

  const uint64_t cellID = make_cell_id();

  Event ev;
  make_side_hit(ev.recP, ev.rawP, cellID, 10.F, -12.5F, 100);
  make_side_hit(ev.recN, ev.rawN, cellID, 10.F, 12.5F, 200);
  SECTION("Empty link collections") { ev.run(algo); }
  SECTION("Missing link collections") {
    algo.process({&ev.recP, &ev.recN, nullptr, nullptr},
                 {ev.recohits.get(), ev.rawhits.get(), &ev.links, &ev.assocs});
  }

  // z from the time difference, also when the truth z is asked for
  REQUIRE(ev.recohits->size() == 1);
  REQUIRE_THAT((*ev.recohits)[0].getPosition().z, Catch::Matchers::WithinAbs(25.0, 1e-4));
  REQUIRE(ev.links.empty());
  REQUIRE(ev.assocs.empty());
}

TEST_CASE("CalorimeterCALOROCRecoLRMerger: attenuation correction and geometric mean",
          "[CalorimeterCALOROCRecoLRMerger][Energy]") {

  auto cfg = make_cfg();
  // single exponential, attenuation length 1000 mm: factor = exp(-L / 1000)
  cfg.attenuationParameters = {1.0, 1000.0, 1000.0};
  eicrecon::CalorimeterCALOROCRecoLRMerger algo("CALOROCCombinerEnergy");
  algo.applyConfig(cfg);
  algo.init();

  const uint64_t cellID = make_cell_id();

  // z = 25: L_P = 10000 - 25 = 9975, L_N = 25 + 10000 = 10025
  // E = sqrt(10 e^{9.975} * 10 e^{10.025}) = 10 e^{10}
  Event ev;
  make_side_hit(ev.recP, ev.rawP, cellID, 10.F, -12.5F, 100);
  make_side_hit(ev.recN, ev.rawN, cellID, 10.F, 12.5F, 200);
  ev.run(algo);

  REQUIRE(ev.recohits->size() == 1);
  REQUIRE_THAT((*ev.recohits)[0].getEnergy(),
               Catch::Matchers::WithinRel(static_cast<float>(10.0 * std::exp(10.0)), 1e-5F));
}

TEST_CASE("CalorimeterCALOROCRecoLRMerger: time is the average of both sides",
          "[CalorimeterCALOROCRecoLRMerger][Timing]") {

  eicrecon::CalorimeterCALOROCRecoLRMerger algo("CALOROCCombinerTime");
  algo.applyConfig(make_cfg());
  algo.init();

  const uint64_t cellID = make_cell_id();

  Event ev;
  make_side_hit(ev.recP, ev.rawP, cellID, 10.F, -10.F, 100);
  make_side_hit(ev.recN, ev.rawN, cellID, 10.F, 30.F, 200);
  ev.run(algo);

  REQUIRE(ev.recohits->size() == 1);
  REQUIRE(ev.rawhits->size() == 1);
  REQUIRE_THAT((*ev.recohits)[0].getTime(), Catch::Matchers::WithinAbs(10.0, 1e-4));
  // the combined raw hit keeps the P-side amplitude and the combined time
  REQUIRE((*ev.rawhits)[0].getAmplitude() == 100);
  REQUIRE((*ev.rawhits)[0].getTimeStamp() == 10);
  REQUIRE((*ev.recohits)[0].getRawHit() == (*ev.rawhits)[0]);
}

TEST_CASE("CalorimeterCALOROCRecoLRMerger: combined hit is linked to the sim hits of both ends",
          "[CalorimeterCALOROCRecoLRMerger][MCLinks]") {

  eicrecon::CalorimeterCALOROCRecoLRMerger algo("CALOROCCombinerLinks");
  algo.applyConfig(make_cfg());
  algo.init();

  const uint64_t cellID = make_cell_id();

  Event ev;
  const auto recP = make_side_hit(ev.recP, ev.rawP, cellID, 10.F, 0.F, 100);
  const auto recN = make_side_hit(ev.recN, ev.rawN, cellID, 10.F, 0.F, 200);

  // Two sim hits (e.g. two primaries) behind the P-side hit and two behind the N-side hit
  // Total energy = 30 + 70 + 50 + 10 = 160
  const std::vector<float> energies{30.F, 70.F, 50.F, 10.F};
  for (std::size_t i = 0; i < energies.size(); ++i) {
    const auto sim = make_sim_hit(ev.sim, cellID, 0.F, energies[i]);
    add_link(i < 2 ? ev.linksP : ev.linksN, i < 2 ? recP : recN, sim);
  }
  // A linked raw hit without a reconstructed hit must not contribute
  auto other_raw = ev.rawP.create();
  auto other_sim = make_sim_hit(ev.sim, cellID, 0.F, 1000.F);
  auto other     = ev.linksP.create();
  other.setFrom(other_raw);
  other.setTo(other_sim);
  ev.run(algo);

  REQUIRE(ev.rawhits->size() == 1);
  REQUIRE(ev.links.size() == energies.size());
  REQUIRE(ev.assocs.size() == energies.size());
  for (std::size_t i = 0; i < energies.size(); ++i) {
    std::size_t n_links = 0;
    for (std::size_t k = 0; k < ev.links.size(); ++k) {
      REQUIRE(ev.links[k].getFrom() == (*ev.rawhits)[0]);
      REQUIRE(ev.assocs[k].getRawHit() == (*ev.rawhits)[0]);
      REQUIRE(ev.assocs[k].getSimHit() == ev.links[k].getTo());
      REQUIRE(ev.assocs[k].getWeight() == ev.links[k].getWeight());
      if (ev.links[k].getTo() == ev.sim[i]) {
        ++n_links;
        REQUIRE_THAT(ev.links[k].getWeight(), Catch::Matchers::WithinAbs(energies[i] / 160., 1e-6));
      }
    }
    REQUIRE(n_links == 1);
  }
}

TEST_CASE("CalorimeterCALOROCRecoLRMerger: hit without the opposite side is dropped",
          "[CalorimeterCALOROCRecoLRMerger][Matching]") {

  eicrecon::CalorimeterCALOROCRecoLRMerger algo("CALOROCCombinerMatching");
  algo.applyConfig(make_cfg());
  algo.init();

  const uint64_t cellID = make_cell_id();

  Event ev; // no N-side hit
  make_side_hit(ev.recP, ev.rawP, cellID, 10.F, 0.F, 100);
  ev.run(algo);

  REQUIRE(ev.recohits->empty());
  REQUIRE(ev.rawhits->empty());
}

TEST_CASE("CalorimeterCALOROCRecoLRMerger: unknown cell ID produces no output",
          "[CalorimeterCALOROCRecoLRMerger][Matching]") {
  eicrecon::CalorimeterCALOROCRecoLRMerger algo("CALOROCCombinerUnknownCell");
  algo.applyConfig(make_cfg());
  algo.init();

  const uint64_t cellID = make_cell_id(255);
  Event ev;
  const auto recP = make_side_hit(ev.recP, ev.rawP, cellID, 10.F, 0.F, 100);
  const auto recN = make_side_hit(ev.recN, ev.rawN, cellID, 10.F, 0.F, 200);
  add_link(ev.linksP, recP, make_sim_hit(ev.sim, cellID, 0.F, 60.F));
  add_link(ev.linksN, recN, make_sim_hit(ev.sim, cellID, 0.F, 40.F));
  ev.run(algo);

  REQUIRE(ev.recohits->empty());
  REQUIRE(ev.rawhits->empty());
  REQUIRE(ev.links.empty());
  REQUIRE(ev.assocs.empty());
}
