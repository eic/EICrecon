// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2023 - 2025, Dmitry Kalinkin

#include <DD4hep/Detector.h>
#include <DD4hep/IDDescriptor.h>
#include <DD4hep/Readout.h>
#include <Evaluator/DD4hepUnits.h>
#include <algorithms/geo.h>
#include <algorithms/logger.h>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <edm4eic/MCRecoCalorimeterHitAssociationCollection.h>
#include <edm4eic/MCRecoCalorimeterHitLinkCollection.h>
#include <edm4hep/CaloHitContributionCollection.h>
#include <edm4hep/EventHeaderCollection.h>
#include <edm4hep/RawCalorimeterHitCollection.h>
#include <edm4hep/SimCalorimeterHitCollection.h>
#include <edm4hep/Vector3f.h>
#include <podio/ObjectID.h>
#include <podio/detail/Link.h>
#include <spdlog/common.h>
#include <spdlog/logger.h>
#include <spdlog/spdlog.h>
#include <cmath>
#include <cstddef>
#include <deque>
#include <gsl/pointers>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "algorithms/calorimetry/CalorimeterHitDigi.h"
#include "algorithms/calorimetry/CalorimeterHitDigiConfig.h"

using eicrecon::CalorimeterHitDigi;
using eicrecon::CalorimeterHitDigiConfig;

TEST_CASE("the clustering algorithm runs", "[CalorimeterHitDigi]") {
  [[maybe_unused]] const float EPSILON = 1e-5;

  std::shared_ptr<spdlog::logger> logger = spdlog::default_logger()->clone("CalorimeterHitDigi");
  logger->set_level(spdlog::level::trace);

  auto detector = algorithms::GeoSvc::instance().detector();
  auto id_desc  = detector->readout("MockCalorimeterHits").idSpec();

  CalorimeterHitDigi algo("test");

  CalorimeterHitDigiConfig cfg;
  cfg.threshold     = 0. /* GeV */;
  cfg.corrMeanScale = "1.";

  // Keep smearing parameters at zero
  cfg.pedSigmaADC = 0;
  cfg.tRes        = 0. * dd4hep::ns;
  cfg.eRes        = {0. * sqrt(dd4hep::GeV), 0., 0. * dd4hep::GeV};
  cfg.readout     = "MockCalorimeterHits";

  SECTION("single hit with couple contributions") {
    cfg.capADC        = 555;
    cfg.dyRangeADC    = 5.0 /* GeV */;
    cfg.pedMeanADC    = 123;
    cfg.resolutionTDC = 1.0 * dd4hep::ns;
    algo.level(algorithms::LogLevel(spdlog::level::trace));
    algo.applyConfig(cfg);
    algo.init();

    auto headers = std::make_unique<edm4hep::EventHeaderCollection>();
    auto header  = headers->create(1, 1, 12345678, 1.0);

    auto calohits = std::make_unique<edm4hep::CaloHitContributionCollection>();
    auto simhits  = std::make_unique<edm4hep::SimCalorimeterHitCollection>();
    auto mhit     = simhits->create(
        id_desc.encode({{"system", 255}, {"x", 0}, {"y", 0}}),     // std::uint64_t cellID,
        1.0 /* GeV */,                                             // float energy
        edm4hep::Vector3f({0. /* mm */, 0. /* mm */, 0. /* mm */}) // edm4hep::Vector3f position
    );
    mhit.addToContributions(calohits->create(
        0,                                                         // std::int32_t PDG
        0.5 /* GeV */,                                             // float energy
        7.0 /* ns */,                                              // float time
        edm4hep::Vector3f({0. /* mm */, 0. /* mm */, 0. /* mm */}) // edm4hep::Vector3f stepPosition
        ));
    mhit.addToContributions(calohits->create(
        0,                                                         // std::int32_t PDG
        0.5 /* GeV */,                                             // float energy
        9.0 /* ns */,                                              // float time
        edm4hep::Vector3f({0. /* mm */, 0. /* mm */, 0. /* mm */}) // edm4hep::Vector3f stepPosition
        ));

    auto rawhits   = std::make_unique<edm4hep::RawCalorimeterHitCollection>();
    auto rawassocs = std::make_unique<edm4eic::MCRecoCalorimeterHitAssociationCollection>();
    edm4eic::MCRecoCalorimeterHitLinkCollection rawlinks;
    algo.process({headers.get(), simhits.get()}, {rawhits.get(), &rawlinks, rawassocs.get()});

    REQUIRE((*rawhits).size() == 1);
    REQUIRE((*rawhits)[0].getCellID() == id_desc.encode({{"system", 255}, {"x", 0}, {"y", 0}}));
    REQUIRE((*rawhits)[0].getAmplitude() == 123 + 111);
    REQUIRE((*rawhits)[0].getTimeStamp() == 7); // currently, earliest contribution is returned

    REQUIRE((*rawassocs).size() == 1);
    REQUIRE((*rawassocs)[0].getSimHit() == (*simhits)[0]);
    REQUIRE((*rawassocs)[0].getRawHit() == (*rawhits)[0]);

    // Validate links collection
    REQUIRE(rawlinks.size() == 1);
    REQUIRE(rawlinks.size() == (*rawassocs).size());

    // Check link from/to relationships match association sim/raw hits
    REQUIRE(rawlinks[0].getFrom() == (*rawhits)[0]);
    REQUIRE(rawlinks[0].getTo() == (*simhits)[0]);

    // Verify weights are normalized (should be 1.0 for single hit)
    REQUIRE_THAT(rawlinks[0].getWeight(), Catch::Matchers::WithinAbs(1.0, EPSILON));
  }

  SECTION("contributions further apart than integrationWindow give separate hits") {
    cfg.capADC            = 555;
    cfg.dyRangeADC        = 5.0 /* GeV */;
    cfg.pedMeanADC        = 123;
    cfg.resolutionTDC     = 1.0 * dd4hep::ns;
    cfg.integrationWindow = 50.0 * dd4hep::ns;
    algo.level(algorithms::LogLevel(spdlog::level::trace));
    algo.applyConfig(cfg);
    algo.init();

    auto headers = std::make_unique<edm4hep::EventHeaderCollection>();
    auto header  = headers->create(1, 1, 12345678, 1.0);

    auto calohits = std::make_unique<edm4hep::CaloHitContributionCollection>();
    auto simhits  = std::make_unique<edm4hep::SimCalorimeterHitCollection>();
    auto mhit     = simhits->create(id_desc.encode({{"system", 255}, {"x", 0}, {"y", 0}}),
                                    1.0 /* GeV */, edm4hep::Vector3f({0., 0., 0.}));
    mhit.addToContributions(
        calohits->create(0, 0.5 /* GeV */, 7.0 /* ns */, edm4hep::Vector3f({0., 0., 0.})));
    mhit.addToContributions(
        calohits->create(0, 0.5 /* GeV */, 109.0 /* ns */, edm4hep::Vector3f({0., 0., 0.})));

    auto rawhits   = std::make_unique<edm4hep::RawCalorimeterHitCollection>();
    auto rawassocs = std::make_unique<edm4eic::MCRecoCalorimeterHitAssociationCollection>();
    edm4eic::MCRecoCalorimeterHitLinkCollection rawlinks;
    algo.process({headers.get(), simhits.get()}, {rawhits.get(), &rawlinks, rawassocs.get()});

    // one hit per window, each with half of the energy, at the time of its first contribution
    REQUIRE((*rawhits).size() == 2);
    REQUIRE((*rawhits)[0].getAmplitude() == 123 + 56);
    REQUIRE((*rawhits)[1].getAmplitude() == 123 + 56);
    REQUIRE((*rawhits)[0].getTimeStamp() == 7);
    REQUIRE((*rawhits)[1].getTimeStamp() == 109);

    // the sim hit is linked to both raw hits
    REQUIRE(rawlinks.size() == 2);
    REQUIRE(rawlinks[0].getTo() == (*simhits)[0]);
    REQUIRE(rawlinks[1].getTo() == (*simhits)[0]);
  }

  SECTION("weights are normalized for several sim hits in a cell") {
    cfg.capADC        = 555;
    cfg.dyRangeADC    = 5.0 /* GeV */;
    cfg.pedMeanADC    = 123;
    cfg.resolutionTDC = 1.0 * dd4hep::ns;
    // use windows, such that the time is also defined for hits without energy
    cfg.integrationWindow = 50.0 * dd4hep::ns;

    std::vector<double> energies;
    std::vector<double> expected_weights;
    SECTION("with energy resolution") {
      cfg.eRes         = {0. * sqrt(dd4hep::GeV), 0.2, 0. * dd4hep::GeV};
      energies         = {0.5, 0.3, 0.2};
      expected_weights = {0.5, 0.3, 0.2};
    }
    SECTION("with energy smeared to zero in some cells") {
      // the smearing factor is clamped to zero for about half of the cells
      cfg.eRes         = {0. * sqrt(dd4hep::GeV), 1000., 0. * dd4hep::GeV};
      energies         = {0.5, 0.3, 0.2};
      expected_weights = {0.5, 0.3, 0.2};
    }
    SECTION("without energy") {
      energies         = {0., 0., 0., 0.};
      expected_weights = {0.25, 0.25, 0.25, 0.25};
    }
    algo.level(algorithms::LogLevel(spdlog::level::trace));
    algo.applyConfig(cfg);
    algo.init();

    auto headers = std::make_unique<edm4hep::EventHeaderCollection>();
    headers->create(1, 1, 12345678, 1.0);

    // several cells, to sample several smearing factors
    const std::size_t n_cells = 16;
    auto calohits             = std::make_unique<edm4hep::CaloHitContributionCollection>();
    auto simhits              = std::make_unique<edm4hep::SimCalorimeterHitCollection>();
    for (std::size_t cell = 0; cell < n_cells; ++cell) {
      for (double energy : energies) {
        auto mhit = simhits->create(
            id_desc.encode({{"system", 255}, {"x", static_cast<int>(cell)}, {"y", 0}}),
            energy /* GeV */, edm4hep::Vector3f({0., 0., 0.}));
        mhit.addToContributions(
            calohits->create(0, energy /* GeV */, 7.0 /* ns */, edm4hep::Vector3f({0., 0., 0.})));
      }
    }

    auto rawhits   = std::make_unique<edm4hep::RawCalorimeterHitCollection>();
    auto rawassocs = std::make_unique<edm4eic::MCRecoCalorimeterHitAssociationCollection>();
    edm4eic::MCRecoCalorimeterHitLinkCollection rawlinks;
    algo.process({headers.get(), simhits.get()}, {rawhits.get(), &rawlinks, rawassocs.get()});

    REQUIRE(rawhits->size() == n_cells);
    REQUIRE(rawlinks.size() == simhits->size());
    REQUIRE(rawassocs->size() == simhits->size());

    for (const auto& rawhit : *rawhits) {
      double sum = 0;
      for (std::size_t i = 0; i < rawlinks.size(); ++i) {
        // links and associations are identical
        REQUIRE(rawlinks[i].getFrom() == (*rawassocs)[i].getRawHit());
        REQUIRE(rawlinks[i].getTo() == (*rawassocs)[i].getSimHit());
        REQUIRE(rawlinks[i].getWeight() == (*rawassocs)[i].getWeight());
        if (rawlinks[i].getFrom() == rawhit) {
          const std::size_t hit = rawlinks[i].getTo().getObjectID().index % energies.size();
          REQUIRE_THAT(rawlinks[i].getWeight(),
                       Catch::Matchers::WithinAbs(expected_weights[hit], EPSILON));
          sum += rawlinks[i].getWeight();
        }
      }
      REQUIRE_THAT(sum, Catch::Matchers::WithinAbs(1.0, EPSILON));
    }
  }
}
