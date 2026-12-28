// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#include <algorithms/geo.h>
#include <algorithms/logger.h>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <edm4eic/CalorimeterHitCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4eic/TrackCollection.h>
#include <edm4eic/TrackPoint.h>
#include <edm4eic/TrackSegmentCollection.h>
#include <edm4hep/Vector3f.h>
#include <podio/RelationRange.h>
#include <cmath>
#include <gsl/pointers>
#include <initializer_list>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "algorithms/pandora/PandoraCalorimeterLayers.h"
#include "algorithms/pandora/PandoraPFA.h"
#include "algorithms/pandora/PandoraPFAConfig.h"
#include "algorithms/pandora/XmlParameterOverride.h"

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::WithinAbs;
using eicrecon::PandoraCaloRegion;
using eicrecon::PandoraCalorimeterLayers;
using eicrecon::PandoraPFA;
using eicrecon::PandoraPFAConfig;

namespace {

constexpr unsigned int kBarrelSystem = 1; // MockCalorimeter_ID
constexpr unsigned int kEndcapSystem = 2; // MockTracker_ID

// An electromagnetic barrel of 9 layers from r = 800 mm, a hadronic barrel from r = 1800 mm, and a
// forward endcap of 10 layers from z = 3000 mm
PandoraPFAConfig makeConfig() {
  PandoraPFAConfig cfg;
  cfg.pandoraSettingsFile = PANDORA_TEST_SETTINGS;
  cfg.calorimeters        = {{.id             = "MockCalorimeter_ID",
                              .region         = PandoraCaloRegion::BARREL,
                              .front          = "800*mm",
                              .acceptanceMin  = "-2000*mm",
                              .acceptanceMax  = "2000*mm",
                              .layerThickness = "40*mm",
                              .nLayers        = 9},
                             {.id             = "MockCalorimeter_ID",
                              .region         = PandoraCaloRegion::BARREL,
                              .front          = "1800*mm",
                              .acceptanceMin  = "-2000*mm",
                              .acceptanceMax  = "2000*mm",
                              .layerThickness = "900*mm",
                              .nLayers        = 1},
                             {.id             = "MockTracker_ID",
                              .region         = PandoraCaloRegion::FORWARD_ENDCAP,
                              .front          = "3000*mm",
                              .acceptanceMin  = "0*mm",
                              .acceptanceMax  = "2000*mm",
                              .layerThickness = "100*mm",
                              .nLayers        = 10}};
  cfg.ecalBarrelImaging   = {.mipEnergy = 0.04, .energyScale = 0.0, .cellSize = 10.};
  cfg.ecalBarrelScFi      = {.mipEnergy = 0.02, .energyScale = 1.0, .cellSize = 25.};
  cfg.hcalEndcapP         = {.mipEnergy = 0.05, .energyScale = 1.0, .cellSize = 50.};
  return cfg;
}

// One event, which can be filled and reconstructed
struct Event {
  edm4eic::CalorimeterHitCollection imaging, scfi, forward, empty;
  edm4eic::TrackCollection tracks;
  edm4eic::TrackSegmentCollection segments;
  edm4eic::ReconstructedParticleCollection particles;

  static void addHit(edm4eic::CalorimeterHitCollection& hits, float x, float y, float z,
                     float energy) {
    auto hit = hits.create();
    hit.setPosition({x, y, z});
    hit.setEnergy(energy);
  }

  // Straight barrel shower at azimuth phi, with 9 ScFi hits of 0.2 GeV
  void addBarrelShower(float phi) {
    for (int i = 0; i < 9; ++i) {
      const float r = 830.F + 40.F * static_cast<float>(i);
      addHit(scfi, r * std::cos(phi), r * std::sin(phi), 0, 0.2F);
    }
  }

  // Straight forward shower in the x-z plane at the given slope, with 10 hits of 0.2 GeV
  void addForwardShower(float slope) {
    for (int i = 0; i < 10; ++i) {
      const float z = 3050.F + 100.F * static_cast<float>(i);
      addHit(forward, slope * z, 0, z, 0.2F);
    }
  }

  void addTrack(edm4hep::Vector3f momentum, const std::vector<edm4eic::TrackPoint>& points) {
    auto track = tracks.create();
    track.setMomentum(momentum);
    track.setCharge(-1);
    track.setPdg(-211);
    auto segment = segments.create();
    segment.setTrack(track);
    for (const auto& point : points) {
      segment.addToPoints(point);
    }
  }

  void process(const PandoraPFA& algo) {
    algo.process({&imaging, &scfi, &empty, &empty, &empty, &empty, &forward, &empty, &segments},
                 {&particles});
  }
};

std::unique_ptr<PandoraPFA> makeAlgorithm(const PandoraPFAConfig& cfg) {
  auto algo = std::make_unique<PandoraPFA>("PandoraPFA");
  algo->level(algorithms::LogLevel::kError);
  algo->applyConfig(cfg);
  algo->init();
  return algo;
}

} // namespace

TEST_CASE("PandoraPFA makes particles from calorimeter hits", "[PandoraPFA]") {
  const auto algo = makeAlgorithm(makeConfig());
  Event event;

  SECTION("no input gives no particles") {
    event.process(*algo);
    REQUIRE(event.particles.empty());
  }

  SECTION("two showers give two neutral particles") {
    event.addBarrelShower(0.F);
    event.addBarrelShower(1.F);
    event.process(*algo);
    REQUIRE(event.particles.size() == 2);
    for (const auto& particle : event.particles) {
      CHECK(particle.getCharge() == 0);
      CHECK(particle.getTracks().empty());
      CHECK_THAT(particle.getEnergy(), WithinAbs(1.8, 1e-4));
    }
  }

  SECTION("position-only hits do not add energy") {
    event.addBarrelShower(0.F);
    for (int i = 0; i < 4; ++i) {
      Event::addHit(event.imaging, 810.F + 40.F * static_cast<float>(i), 0, 0, 0.5F);
    }
    event.process(*algo);
    REQUIRE(event.particles.size() == 1);
    CHECK_THAT(event.particles[0].getEnergy(), WithinAbs(1.8, 1e-4));
  }
}

TEST_CASE("PandoraPFA associates tracks and clusters", "[PandoraPFA]") {
  const auto algo = makeAlgorithm(makeConfig());
  Event event;

  SECTION("barrel track with a cluster and a separate neutral cluster") {
    event.addBarrelShower(0.F);
    event.addBarrelShower(1.F);
    // The points are not in order, and the one with the shortest path is on the front face
    event.addTrack({5, 0, 0}, {{.system     = kBarrelSystem,
                                .position   = {1950, 0, 0},
                                .momentum   = {5, 0, 0},
                                .pathlength = 1950},
                               {.system     = kBarrelSystem,
                                .position   = {800, 0, 0},
                                .momentum   = {5, 0, 0},
                                .pathlength = 800}});
    event.process(*algo);
    REQUIRE(event.particles.size() == 2);
    const bool chargedFirst = event.particles[0].getCharge() != 0;
    const auto charged      = event.particles[chargedFirst ? 0 : 1];
    const auto neutral      = event.particles[chargedFirst ? 1 : 0];

    CHECK(charged.getCharge() == -1);
    CHECK(charged.getType() == 1); // number of clusters
    REQUIRE(charged.getTracks().size() == 1);
    CHECK(charged.getTracks()[0] == event.tracks[0]);
    CHECK_THAT(charged.getMass(), WithinAbs(0.1396, 1e-4));
    CHECK_THAT(charged.getEnergy(), WithinAbs(std::hypot(5., 0.1396), 1e-3));

    CHECK(neutral.getCharge() == 0);
    CHECK_THAT(neutral.getEnergy(), WithinAbs(1.8, 1e-4));
  }

  SECTION("forward track which crosses the barrel surface outside of the barrel") {
    const float slope = 0.3F;
    event.addForwardShower(slope);
    event.addTrack({1.5, 0, 5}, {{.system     = kBarrelSystem,
                                  .position   = {800, 0, 800 / slope},
                                  .momentum   = {1.5, 0, 5},
                                  .pathlength = 2784},
                                 {.system     = kEndcapSystem,
                                  .position   = {slope * 3000, 0, 3000},
                                  .momentum   = {1.5, 0, 5},
                                  .pathlength = 3132}});
    event.process(*algo);
    REQUIRE(event.particles.size() == 1);
    CHECK(event.particles[0].getCharge() == -1);
    CHECK(event.particles[0].getType() == 1); // number of clusters
  }

  SECTION("track which does not reach a calorimeter") {
    event.addTrack({0.1, 0, 0}, {});
    event.process(*algo);
    REQUIRE(event.particles.size() == 1);
    CHECK(event.particles[0].getCharge() == -1);
    CHECK(event.particles[0].getType() == 0); // number of clusters
  }
}

TEST_CASE("PandoraPFA recovers after an event with invalid input", "[PandoraPFA]") {
  const auto algo = makeAlgorithm(makeConfig());

  Event bad;
  bad.addBarrelShower(1.F);
  Event::addHit(bad.scfi, 830, 0, 0, std::numeric_limits<float>::quiet_NaN());
  bad.process(*algo);
  CHECK(bad.particles.empty());

  Event good;
  good.addBarrelShower(0.F);
  good.process(*algo);
  CHECK(good.particles.size() == 1);
}

TEST_CASE("PandoraPFA does not start without valid settings", "[PandoraPFA]") {
  auto cfg = makeConfig();

  SECTION("missing settings file") {
    cfg.pandoraSettingsFile = "does_not_exist.xml";
    REQUIRE_THROWS_AS(makeAlgorithm(cfg), std::runtime_error);
  }
  SECTION("override of an unknown parameter") {
    cfg.settingsOverrides = {"PfoCreation/NoSuchParameter=1"};
    REQUIRE_THROWS_AS(makeAlgorithm(cfg), std::runtime_error);
  }
  SECTION("no calorimeters") {
    cfg.calorimeters.clear();
    REQUIRE_THROWS_AS(makeAlgorithm(cfg), std::runtime_error);
  }
  SECTION("MIP energy of zero") {
    cfg.ecalBarrelScFi.mipEnergy = 0;
    REQUIRE_THROWS_AS(makeAlgorithm(cfg), std::runtime_error);
  }
}

TEST_CASE("PandoraPFA uses the settings overrides", "[PandoraPFA]") {
  auto cfg              = makeConfig();
  cfg.settingsOverrides = {"PfoCreation/MinClusterHadronicEnergy=10"};
  const auto algo       = makeAlgorithm(cfg);

  Event event;
  event.addBarrelShower(0.F);
  event.process(*algo);
  CHECK(event.particles.empty());
}

TEST_CASE("Pandora XML overrides", "[PandoraPFA]") {
  const std::string xml = "<pandora><algorithm type=\"Parent\"><Cut>1</Cut>"
                          "<algorithm type=\"Daughter\"><Cut>2</Cut></algorithm>"
                          "</algorithm></pandora>";

  SECTION("only the requested algorithm is changed") {
    const auto changed = eicrecon::applyXmlParameterOverrides(xml, {"Daughter/Cut=3.5"});
    CHECK_THAT(changed, ContainsSubstring("<Cut>1</Cut>"));
    CHECK_THAT(changed, ContainsSubstring("<Cut>3.5</Cut>"));
    CHECK_THAT(changed, !ContainsSubstring("<Cut>2</Cut>"));
  }
  SECTION("invalid overrides are rejected") {
    for (const std::string entry :
         {"Daughter/Other=1", "Other/Cut=1", "Cut=1", "Daughter/Cut", "/Cut=1", "Daughter/=1"}) {
      CAPTURE(entry);
      CHECK_THROWS_AS(eicrecon::applyXmlParameterOverrides(xml, {entry}), std::runtime_error);
    }
  }
  SECTION("invalid XML is rejected") {
    CHECK_THROWS_AS(eicrecon::applyXmlParameterOverrides("<pandora>", {}), std::runtime_error);
  }
}

TEST_CASE("Pandora pseudo-layers", "[PandoraPFA]") {
  const auto cfg = makeConfig();
  const PandoraCalorimeterLayers layers(cfg.calorimeters,
                                        *algorithms::GeoSvc::instance().detector());

  // Barrel: layers 1 to 9, followed directly by the hadronic calorimeter
  CHECK(layers.pseudoLayer(0, 0, 0) == 1);
  CHECK(layers.pseudoLayer(801, 0, 0) == 1);
  CHECK(layers.pseudoLayer(0, -841, 1500) == 2);
  CHECK(layers.pseudoLayer(1159, 0, 0) == 9);
  CHECK(layers.pseudoLayer(1500, 0, 0) == 9);
  CHECK(layers.pseudoLayer(0, 2000, 0) == 10);
  // Endcap: also where its radius is that of the barrel
  CHECK(layers.pseudoLayer(100, 0, 3001) == 1);
  CHECK(layers.pseudoLayer(1000, 0, 3101) == 2);
  CHECK(layers.pseudoLayer(1900, 0, 3999) == 10);
  CHECK(layers.pseudoLayer(1900, 0, 9999) == 10);
}
