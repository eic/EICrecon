// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2023, Dmitry Kalinkin

#include <DD4hep/Detector.h>
#include <DD4hep/IDDescriptor.h>
#include <DD4hep/Readout.h>
#include <Evaluator/DD4hepUnits.h>
#include <algorithms/geo.h>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <edm4eic/CalorimeterHitCollection.h>
#include <edm4eic/ProtoClusterCollection.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/Vector3f.h>
#include <podio/ObjectID.h>
#include <podio/RelationRange.h>
#include <spdlog/common.h>
#include <spdlog/logger.h>
#include <spdlog/spdlog.h>
#include <cmath>
#include <cstddef>
#include <gsl/pointers>
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "algorithms/calorimetry/CalorimeterIslandCluster.h"
#include "algorithms/calorimetry/CalorimeterIslandClusterConfig.h"

using eicrecon::CalorimeterIslandCluster;
using eicrecon::CalorimeterIslandClusterConfig;

TEST_CASE("the clustering algorithm runs", "[CalorimeterIslandCluster]") {
  CalorimeterIslandCluster algo("CalorimeterIslandCluster");

  std::shared_ptr<spdlog::logger> logger =
      spdlog::default_logger()->clone("CalorimeterIslandCluster");
  logger->set_level(spdlog::level::trace);

  CalorimeterIslandClusterConfig cfg;
  cfg.minClusterHitEdep    = 0. * dd4hep::GeV;
  cfg.minClusterCenterEdep = 0. * dd4hep::GeV;

  auto detector = algorithms::GeoSvc::instance().detector();
  auto id_desc  = detector->readout("MockCalorimeterHits").idSpec();

  SECTION("without splitting") {
    bool use_adjacencyMatrix = GENERATE(false, true);
    cfg.splitCluster         = false;
    if (use_adjacencyMatrix) {
      cfg.adjacencyMatrix = "abs(x_1 - x_2) + abs(y_1 - y_2) == 1";
      cfg.readout         = "MockCalorimeterHits";
    } else {
      cfg.localDistXY = {1 * dd4hep::mm, 1 * dd4hep::mm};
    }
    algo.applyConfig(cfg);
    algo.init();

    SECTION("on a single cell") {
      edm4eic::CalorimeterHitCollection hits_coll;
      hits_coll.create(
          id_desc.encode({{"system", 255}, {"x", 0}, {"y", 0}}), // std::uint64_t cellID,
          5.0,                                                   // float energy,
          0.0,                                                   // float energyError,
          0.0,                                                   // float time,
          0.0,                                                   // float timeError,
          edm4hep::Vector3f(0.0, 0.0, 0.0),                      // edm4hep::Vector3f position,
          edm4hep::Vector3f(0.0, 0.0, 0.0),                      // edm4hep::Vector3f dimension,
          0,                                                     // std::int32_t sector,
          0,                                                     // std::int32_t layer,
          edm4hep::Vector3f(0.0, 0.0, 0.0)                       // edm4hep::Vector3f local
      );
      auto protoclust_coll = std::make_unique<edm4eic::ProtoClusterCollection>();
      algo.process({&hits_coll}, {protoclust_coll.get()});

      REQUIRE((*protoclust_coll).size() == 1);
      REQUIRE((*protoclust_coll)[0].hits_size() == 1);
      REQUIRE((*protoclust_coll)[0].weights_size() == 1);
    }

    SECTION("on two separated cells") {
      edm4eic::CalorimeterHitCollection hits_coll;
      hits_coll.create(0,                                // std::uint64_t cellID,
                       5.0,                              // float energy,
                       0.0,                              // float energyError,
                       0.0,                              // float time,
                       0.0,                              // float timeError,
                       edm4hep::Vector3f(0.0, 0.0, 0.0), // edm4hep::Vector3f position,
                       edm4hep::Vector3f(1.0, 1.0, 0.0), // edm4hep::Vector3f dimension,
                       0,                                // std::int32_t sector,
                       0,                                // std::int32_t layer,
                       edm4hep::Vector3f(0.0, 0.0, 0.0)  // edm4hep::Vector3f local
      );
      hits_coll.create(1,                                // std::uint64_t cellID,
                       6.0,                              // float energy,
                       0.0,                              // float energyError,
                       0.0,                              // float time,
                       0.0,                              // float timeError,
                       edm4hep::Vector3f(0.0, 0.0, 0.0), // edm4hep::Vector3f position,
                       edm4hep::Vector3f(1.0, 1.0, 0.0), // edm4hep::Vector3f dimension,
                       0,                                // std::int32_t sector,
                       0,                                // std::int32_t layer,
                       edm4hep::Vector3f(1.1 /* mm */, 1.1 /* mm */, 0.0) // edm4hep::Vector3f local
      );
      auto protoclust_coll = std::make_unique<edm4eic::ProtoClusterCollection>();
      algo.process({&hits_coll}, {protoclust_coll.get()});

      REQUIRE((*protoclust_coll).size() == 2);
      REQUIRE((*protoclust_coll)[0].hits_size() == 1);
      REQUIRE((*protoclust_coll)[0].weights_size() == 1);
      REQUIRE((*protoclust_coll)[1].hits_size() == 1);
      REQUIRE((*protoclust_coll)[1].weights_size() == 1);
    }

    SECTION("on two adjacent cells") {
      edm4eic::CalorimeterHitCollection hits_coll;
      hits_coll.create(
          id_desc.encode({{"system", 255}, {"x", 0}, {"y", 0}}), // std::uint64_t cellID,
          5.0,                                                   // float energy,
          0.0,                                                   // float energyError,
          0.0,                                                   // float time,
          0.0,                                                   // float timeError,
          edm4hep::Vector3f(0.0, 0.0, 0.0),                      // edm4hep::Vector3f position,
          edm4hep::Vector3f(1.0, 1.0, 0.0),                      // edm4hep::Vector3f dimension,
          0,                                                     // std::int32_t sector,
          0,                                                     // std::int32_t layer,
          edm4hep::Vector3f(0.0, 0.0, 0.0)                       // edm4hep::Vector3f local
      );
      hits_coll.create(
          id_desc.encode({{"system", 255}, {"x", 1}, {"y", 0}}), // std::uint64_t cellID,
          6.0,                                                   // float energy,
          0.0,                                                   // float energyError,
          0.0,                                                   // float time,
          0.0,                                                   // float timeError,
          edm4hep::Vector3f(0.0, 0.0, 0.0),                      // edm4hep::Vector3f position,
          edm4hep::Vector3f(1.0, 1.0, 0.0),                      // edm4hep::Vector3f dimension,
          0,                                                     // std::int32_t sector,
          0,                                                     // std::int32_t layer,
          edm4hep::Vector3f(0.9 /* mm */, 0.9 /* mm */, 0.0)     // edm4hep::Vector3f local
      );
      auto protoclust_coll = std::make_unique<edm4eic::ProtoClusterCollection>();
      algo.process({&hits_coll}, {protoclust_coll.get()});

      REQUIRE((*protoclust_coll).size() == 1);
      REQUIRE((*protoclust_coll)[0].hits_size() == 2);
      REQUIRE((*protoclust_coll)[0].weights_size() == 2);
    }
  }

  SECTION("run on three adjacent cells") {
    bool use_adjacencyMatrix = GENERATE(false, true);
    if (use_adjacencyMatrix) {
      cfg.adjacencyMatrix = "abs(x_1 - x_2) + abs(y_1 - y_2) == 1";
    } else {
      cfg.localDistXY = {1 * dd4hep::mm, 1 * dd4hep::mm};
    }
    bool disalow_diagonal_peaks = GENERATE(false, true);
    if (disalow_diagonal_peaks) {
      cfg.peakNeighbourhoodMatrix = "max(abs(x_1 - x_2), abs(y_1 - y_2)) == 1";
    } else {
      cfg.peakNeighbourhoodMatrix = "abs(x_1 - x_2) + abs(y_1 - y_2) == 1";
    }
    cfg.readout = "MockCalorimeterHits";

    cfg.splitCluster = GENERATE(false, true);
    if (cfg.splitCluster) {
      cfg.transverseEnergyProfileMetric = "localDistXY";
      cfg.transverseEnergyProfileScale =
          std::numeric_limits<decltype(cfg.transverseEnergyProfileScale)>::infinity();
    }
    cfg.localDistXY = {1 * dd4hep::mm, 1 * dd4hep::mm};
    algo.applyConfig(cfg);
    algo.init();

    edm4eic::CalorimeterHitCollection hits_coll;
    hits_coll.create(id_desc.encode({{"system", 255}, {"x", 0}, {"y", 0}}), // std::uint64_t cellID,
                     5.0,                                                   // float energy,
                     0.0,                                                   // float energyError,
                     0.0,                                                   // float time,
                     0.0,                                                   // float timeError,
                     edm4hep::Vector3f(0.0, 0.0, 0.0), // edm4hep::Vector3f position,
                     edm4hep::Vector3f(1.0, 1.0, 0.0), // edm4hep::Vector3f dimension,
                     0,                                // std::int32_t sector,
                     0,                                // std::int32_t layer,
                     edm4hep::Vector3f(0.0, 0.0, 0.0)  // edm4hep::Vector3f local
    );
    hits_coll.create(id_desc.encode({{"system", 255}, {"x", 1}, {"y", 0}}), // std::uint64_t cellID,
                     1.0,                                                   // float energy,
                     0.0,                                                   // float energyError,
                     0.0,                                                   // float time,
                     0.0,                                                   // float timeError,
                     edm4hep::Vector3f(0.0, 0.0, 0.0), // edm4hep::Vector3f position,
                     edm4hep::Vector3f(1.0, 1.0, 0.0), // edm4hep::Vector3f dimension,
                     0,                                // std::int32_t sector,
                     0,                                // std::int32_t layer,
                     edm4hep::Vector3f(0.9 /* mm */, 0.9 /* mm */, 0.0) // edm4hep::Vector3f local
    );

    bool test_diagonal_cluster = GENERATE(false, true);
    // If false, test a cluster with two maxima:
    //  XxX
    // If true, test a diagonal cluster:
    //  Xx
    //   X
    // The idea is to test whether peakNeighbourhoodMatrix allows increasing
    // peak resolution threshold while keeping the Island algorithm the same.
    hits_coll.create(
        id_desc.encode({{"system", 255},
                        {"x", test_diagonal_cluster ? 1 : 2},
                        {"y", test_diagonal_cluster ? 1 : 0}}), // std::uint64_t cellID,
        6.0,                                                    // float energy,
        0.0,                                                    // float energyError,
        0.0,                                                    // float time,
        0.0,                                                    // float timeError,
        edm4hep::Vector3f(0.0, 0.0, 0.0),                       // edm4hep::Vector3f position,
        edm4hep::Vector3f(1.0, 1.0, 0.0),                       // edm4hep::Vector3f dimension,
        0,                                                      // std::int32_t sector,
        0,                                                      // std::int32_t layer,
        edm4hep::Vector3f(1.8 /* mm */, 1.8 /* mm */, 0.0)      // edm4hep::Vector3f local
    );
    auto protoclust_coll = std::make_unique<edm4eic::ProtoClusterCollection>();
    algo.process({&hits_coll}, {protoclust_coll.get()});

    bool expect_two_peaks = cfg.splitCluster;
    if (cfg.splitCluster && disalow_diagonal_peaks) {
      expect_two_peaks = not test_diagonal_cluster;
    }
    if (expect_two_peaks) {
      REQUIRE((*protoclust_coll).size() == 2);
      REQUIRE((*protoclust_coll)[0].hits_size() == 3);
      REQUIRE((*protoclust_coll)[0].weights_size() == 3);
      for (double weight : (*protoclust_coll)[0].getWeights()) {
        double energy_fraction =
            hits_coll[0].getEnergy() / (hits_coll[0].getEnergy() + hits_coll[2].getEnergy());
        REQUIRE_THAT(weight, Catch::Matchers::WithinAbs(energy_fraction, 1e-5));
      }
      REQUIRE((*protoclust_coll)[1].hits_size() == 3);
      REQUIRE((*protoclust_coll)[1].weights_size() == 3);
      for (double weight : (*protoclust_coll)[1].getWeights()) {
        double energy_fraction =
            hits_coll[2].getEnergy() / (hits_coll[0].getEnergy() + hits_coll[2].getEnergy());
        REQUIRE_THAT(weight, Catch::Matchers::WithinAbs(energy_fraction, 1e-5));
      }
    } else {
      REQUIRE((*protoclust_coll).size() == 1);
      REQUIRE((*protoclust_coll)[0].hits_size() == 3);
      REQUIRE((*protoclust_coll)[0].weights_size() == 3);
    }
  }

  SECTION("with non-zero hit and center energy thresholds") {
    cfg.minClusterHitEdep    = 0.5 * edm4eic::unit::GeV;
    cfg.minClusterCenterEdep = 3.0 * edm4eic::unit::GeV;
    cfg.splitCluster         = false;
    cfg.localDistXY          = {1 * dd4hep::mm, 1 * dd4hep::mm};
    algo.applyConfig(cfg);
    algo.init();

    // Hits along a diagonal, each 0.9 mm apart in local x and y (neighbours within 1 mm):
    //  [0] 1.0 GeV  above hit threshold, below center threshold: absorbed into cluster of [1]
    //  [1] 6.0 GeV  cluster center
    //  [2] 0.1 GeV  below hit threshold: excluded, breaks the chain between [1] and [3]
    //  [3] 5.0 GeV  cluster center of a separate cluster
    //  [4] 1.0 GeV  isolated, below center threshold: no cluster
    struct HitSpec {
      float energy;
      float local;
    };
    const std::vector<HitSpec> specs{{.energy = 1.0, .local = 0.0},
                                     {.energy = 6.0, .local = 0.9},
                                     {.energy = 0.1, .local = 1.8},
                                     {.energy = 5.0, .local = 2.7},
                                     {.energy = 1.0, .local = 10.0}};
    edm4eic::CalorimeterHitCollection hits_coll;
    for (std::size_t i = 0; i < specs.size(); ++i) {
      hits_coll.create(i,                                // std::uint64_t cellID,
                       specs[i].energy,                  // float energy,
                       0.0,                              // float energyError,
                       0.0,                              // float time,
                       0.0,                              // float timeError,
                       edm4hep::Vector3f(0.0, 0.0, 0.0), // edm4hep::Vector3f position,
                       edm4hep::Vector3f(1.0, 1.0, 0.0), // edm4hep::Vector3f dimension,
                       0,                                // std::int32_t sector,
                       0,                                // std::int32_t layer,
                       edm4hep::Vector3f(specs[i].local, specs[i].local, 0.0) // local
      );
    }
    auto protoclust_coll = std::make_unique<edm4eic::ProtoClusterCollection>();
    algo.process({&hits_coll}, {protoclust_coll.get()});

    REQUIRE((*protoclust_coll).size() == 2);

    std::set<std::size_t> clustered;
    std::vector<std::set<std::size_t>> clusters;
    for (const auto& pcl : *protoclust_coll) {
      REQUIRE(pcl.hits_size() == pcl.weights_size());
      auto& cluster = clusters.emplace_back();
      for (const auto& hit : pcl.getHits()) {
        cluster.insert(hit.getObjectID().index);
        clustered.insert(hit.getObjectID().index);
      }
    }
    // sub-threshold hit [2] and isolated low-energy hit [4] are not clustered
    REQUIRE(clustered == std::set<std::size_t>{0, 1, 3});
    // hit [0] below center threshold is absorbed by neighbour [1]
    REQUIRE(
        (clusters[0] == std::set<std::size_t>{0, 1} || clusters[1] == std::set<std::size_t>{0, 1}));
    REQUIRE((clusters[0] == std::set<std::size_t>{3} || clusters[1] == std::set<std::size_t>{3}));
  }
}

TEST_CASE("cross-sector neighbours use a cylindrical box", "[CalorimeterIslandCluster]") {
  CalorimeterIslandCluster algo("CalorimeterIslandCluster");

  CalorimeterIslandClusterConfig cfg;
  cfg.minClusterHitEdep    = 0. * dd4hep::GeV;
  cfg.minClusterCenterEdep = 0. * dd4hep::GeV;
  cfg.splitCluster         = false;
  cfg.localDistXY          = {1 * dd4hep::mm, 1 * dd4hep::mm};
  cfg.sectorDist           = 80 * dd4hep::mm;
  algo.applyConfig(cfg);
  algo.init();

  // one hit at (rho, phi) = (800 mm, phi1) in sector 1, one at (rho2, phi2) in sector 2, dz apart
  auto n_clusters = [&](double phi1, double rho2, double phi2, double dz) {
    const double r = 800.; // mm
    edm4eic::CalorimeterHitCollection hits_coll;
    hits_coll.create(0, 5.0, 0.0, 0.0, 0.0,
                     edm4hep::Vector3f(r * std::cos(phi1), r * std::sin(phi1), 0.0),
                     edm4hep::Vector3f(1.0, 1.0, 1.0), 1, 0, edm4hep::Vector3f(0.0, 0.0, 0.0));
    hits_coll.create(1, 6.0, 0.0, 0.0, 0.0,
                     edm4hep::Vector3f(rho2 * std::cos(phi2), rho2 * std::sin(phi2), dz),
                     edm4hep::Vector3f(1.0, 1.0, 1.0), 2, 0, edm4hep::Vector3f(0.0, 0.0, 0.0));
    auto protoclust_coll = std::make_unique<edm4eic::ProtoClusterCollection>();
    algo.process({&hits_coll}, {protoclust_coll.get()});
    return protoclust_coll->size();
  };

  SECTION("40 mm apart in rho dphi, 500 mm apart in z") {
    // z is not used: one cluster
    REQUIRE(n_clusters(0.0, 800., 0.05, 500.) == 1);
  }

  SECTION("120 mm apart in rho dphi") { REQUIRE(n_clusters(0.0, 800., 0.15, 0.) == 2); }

  SECTION("100 mm apart in rho") { REQUIRE(n_clusters(0.0, 900., 0.0, 0.) == 2); }

  SECTION("across the phi = +-pi seam") {
    // dphi must wrap to 0.05 rad, not 2 pi - 0.05
    REQUIRE(n_clusters(M_PI - 0.025, 800., -M_PI + 0.025, 500.) == 1);
  }
}
