// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#include <Objects/CartesianVector.h>
#include <algorithms/geo.h>
#include <algorithms/logger.h>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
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
#include <catch2/matchers/catch_matchers_container_properties.hpp>
#include <cmath>
#include <fstream>
#include <gsl/pointers>
#include <initializer_list>
#include <limits>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "algorithms/pandora/PandoraBFieldPlugin.h"
#include "algorithms/pandora/PandoraCalorimeterLayers.h"
#include "algorithms/pandora/PandoraCoordinates.h"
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

  // Low energy cluster in the last ScFi layers, at a distance y from the x axis
  void addFragment(float y) {
    for (int i = 4; i < 9; ++i) {
      addHit(scfi, 830.F + 40.F * static_cast<float>(i), y, 0, 0.15F);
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
      CHECK(particle.getPDG() == 22);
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

  SECTION("electron") {
    event.addBarrelShower(0.F);
    event.addTrack({1.8, 0, 0}, {{.system     = kBarrelSystem,
                                  .position   = {800, 0, 0},
                                  .momentum   = {1.8, 0, 0},
                                  .pathlength = 800}});
    event.process(*algo);
    REQUIRE(event.particles.size() == 1);
    CHECK(event.particles[0].getPDG() == 11);
    CHECK_THAT(event.particles[0].getMass(), WithinAbs(0.511e-3, 1e-5));
  }

  SECTION("two tracks with the same cluster") {
    event.addBarrelShower(0.F);
    for (const float y : {0.F, 10.F}) {
      event.addTrack({3, 0, 0}, {{.system     = kBarrelSystem,
                                  .position   = {800, y, 0},
                                  .momentum   = {3, 0, 0},
                                  .pathlength = 800}});
    }
    event.process(*algo);
    REQUIRE(event.particles.size() == 2);
    int clusters = 0;
    for (const auto& particle : event.particles) {
      CHECK(particle.getCharge() == -1);
      clusters += particle.getType();
    }
    CHECK(clusters == 1);
  }

  SECTION("fragment of the shower of a track") {
    event.addBarrelShower(0.F);
    event.addFragment(150.F);

    // Without the track, this is another particle
    event.process(*algo);
    REQUIRE(event.particles.size() == 2);

    event.particles.clear();
    event.addTrack({5, 0, 0}, {{.system     = kBarrelSystem,
                                .position   = {800, 0, 0},
                                .momentum   = {5, 0, 0},
                                .pathlength = 800}});
    event.process(*algo);
    REQUIRE(event.particles.size() == 1);
    CHECK(event.particles[0].getCharge() == -1);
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

TEST_CASE("PandoraPFA ignores hits without a finite energy", "[PandoraPFA]") {
  const auto algo = makeAlgorithm(makeConfig());
  Event event;
  event.addBarrelShower(0.F);
  Event::addHit(event.scfi, 830, 10, 0, std::numeric_limits<float>::quiet_NaN());
  Event::addHit(event.scfi, 830, 0, 10, std::numeric_limits<float>::infinity());
  event.process(*algo);
  REQUIRE(event.particles.size() == 1);
  CHECK_THAT(event.particles[0].getEnergy(), WithinAbs(1.8, 1e-4));
}

TEST_CASE("Pandora coordinates and magnetic field", "[PandoraPFA]") {
  // Position and momentum of a track with charge +1 in a field bz, after a turn by a small angle
  const double bz   = GENERATE(-1.7, 1.7);
  const double turn = bz > 0 ? -0.1 : 0.1; // clockwise for a field along +z, seen from +z
  const edm4hep::Vector3f before(1, 0, 0.5);
  const edm4hep::Vector3f after(std::cos(turn), std::sin(turn), 0.5);

  const eicrecon::PandoraCoordinates coordinates(bz);
  const auto a = coordinates.toPandora(before);
  const auto b = coordinates.toPandora(after);
  CHECK(a.GetX() * b.GetY() - a.GetY() * b.GetX() < 0); // as in a field along +z
  CHECK(coordinates.fromPandora(b) == after);

  const eicrecon::PandoraBFieldPlugin field(bz);
  CHECK_THAT(field.GetBField({0, 0, 0}), WithinAbs(1.7, 1e-6));
  CHECK(eicrecon::PandoraBFieldPlugin(0).GetBField({0, 0, 0}) > 0);
}

TEST_CASE("PandoraPFA recovers after an event with invalid input", "[PandoraPFA]") {
  const auto algo = makeAlgorithm(makeConfig());

  Event bad;
  bad.addBarrelShower(1.F);
  Event::addHit(bad.scfi, std::numeric_limits<float>::quiet_NaN(), 0, 0, 0.2F);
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
  cfg.settingsOverrides = {"PfoCreation/MinClusterHadronicEnergy=10",
                           "PfoCreation/MinClusterElectromagneticEnergy=10"};
  const auto algo       = makeAlgorithm(cfg);

  Event event;
  event.addBarrelShower(0.F);
  event.process(*algo);
  CHECK(event.particles.empty());
}

TEST_CASE("PandoraPFA uses the settings values of the configuration", "[PandoraPFA]") {
  auto cfg                                        = makeConfig();
  cfg.pfoCreation.minClusterHadronicEnergy        = 10;
  cfg.pfoCreation.minClusterElectromagneticEnergy = 10;
  const auto algo                                 = makeAlgorithm(cfg);

  Event event;
  event.addBarrelShower(0.F);
  event.process(*algo);
  CHECK(event.particles.empty());
}

TEST_CASE("Pandora settings file has the default values of the configuration", "[PandoraPFA]") {
  std::ifstream stream(PANDORA_TEST_SETTINGS);
  std::stringstream content;
  content << stream.rdbuf();
  REQUIRE(stream);

  const auto values = eicrecon::pandoraSettingsValues(PandoraPFAConfig{});
  CHECK(values.size() == 27);
  std::vector<std::string> changed;
  eicrecon::applyXmlParameterOverrides(content.str(), {}, values, &changed);
  CHECK_THAT(changed, Catch::Matchers::IsEmpty());
}

TEST_CASE("Pandora XML values", "[PandoraPFA]") {
  const std::string xml = "<pandora><Plugin><Cut>1</Cut></Plugin>"
                          "<algorithm type=\"Parent\"><Cut>2</Cut>"
                          "<algorithm type=\"Daughter\"/></algorithm></pandora>";
  std::vector<std::string> changed;

  SECTION("a value is changed, or added to a section which does not have it") {
    const auto result = eicrecon::applyXmlParameterOverrides(
        xml, {}, {"Plugin/Cut=3", "Daughter/Cut=4", "Parent/Cut=2.0"}, &changed);
    CHECK_THAT(result, ContainsSubstring("<Cut>3</Cut>"));
    CHECK_THAT(result, ContainsSubstring("<Cut>4</Cut>"));
    CHECK(changed == std::vector<std::string>{"Plugin/Cut: 1 -> 3", "Daughter/Cut: not set -> 4"});
  }
  SECTION("a value for a section which is not present is ignored") {
    const auto result = eicrecon::applyXmlParameterOverrides(xml, {}, {"Other/Cut=3"}, &changed);
    CHECK_THAT(result, !ContainsSubstring("3"));
    CHECK(changed.empty());
  }
  SECTION("overrides are applied after the values") {
    const auto result =
        eicrecon::applyXmlParameterOverrides(xml, {"Plugin/Cut=5"}, {"Plugin/Cut=3"}, &changed);
    CHECK_THAT(result, ContainsSubstring("<Cut>5</Cut>"));
    CHECK_THAT(result, !ContainsSubstring("<Cut>3</Cut>"));
  }
  SECTION("values which are not of the form Section/Parameter=value are rejected") {
    CHECK_THROWS_AS(eicrecon::applyXmlParameterOverrides(xml, {}, {"Cut=1"}), std::runtime_error);
  }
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
  SECTION("nested algorithms and plugins are changed") {
    const std::string nested = "<pandora><Plugin><Cut>1</Cut></Plugin>"
                               "<algorithm type=\"Parent\"><list><algorithm type=\"Daughter\">"
                               "<Cut>2</Cut></algorithm></list></algorithm></pandora>";
    const auto changed =
        eicrecon::applyXmlParameterOverrides(nested, {"Plugin/Cut=3", "Daughter/Cut=4"});
    CHECK_THAT(changed, ContainsSubstring("<Cut>3</Cut>"));
    CHECK_THAT(changed, ContainsSubstring("<Cut>4</Cut>"));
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
