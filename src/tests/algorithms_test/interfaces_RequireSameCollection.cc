// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon Authors

#include <catch2/catch_test_macros.hpp>
#include <edm4eic/ClusterCollection.h>
#include <edm4eic/TrackClusterMatchCollection.h>
#include <podio/ObjectID.h>
#include <stdexcept>

#include "algorithms/interfaces/RequireSameCollection.h"

namespace {
const auto get_cluster = [](const auto& match) { return match.getCluster(); };
} // namespace

TEST_CASE("requireSameCollection checks that relations point into the target collection",
          "[RequireSameCollection]") {

  edm4eic::ClusterCollection clusters;
  auto cl0 = clusters.create();
  auto cl1 = clusters.create();

  edm4eic::ClusterCollection other_clusters;
  auto other0 = other_clusters.create();

  edm4eic::TrackClusterMatchCollection matches;

  SECTION("empty relation collection passes") {
    REQUIRE_NOTHROW(eicrecon::requireSameCollection(matches, get_cluster, clusters, "test"));
  }

  SECTION("unset relations are skipped") {
    matches.create();
    REQUIRE_NOTHROW(eicrecon::requireSameCollection(matches, get_cluster, clusters, "test"));
  }

  SECTION("unregistered collections: identity fallback") {
    // collections outside a Frame all carry the 'untracked' collection ID,
    // so the check has to compare object identity
    matches.create().setCluster(cl0);
    matches.create().setCluster(cl1);
    REQUIRE(eicrecon::isElementOf(cl1, clusters));
    REQUIRE_FALSE(eicrecon::isElementOf(other0, clusters));
    REQUIRE_NOTHROW(eicrecon::requireSameCollection(matches, get_cluster, clusters, "test"));
    REQUIRE_THROWS_AS(eicrecon::requireSameCollection(matches, get_cluster, other_clusters, "test"),
                      std::runtime_error);

    matches.create().setCluster(other0);
    REQUIRE_THROWS_AS(eicrecon::requireSameCollection(matches, get_cluster, clusters, "test"),
                      std::runtime_error);
  }

  SECTION("registered collections: collection ID comparison") {
    clusters.setID(0x1001);
    other_clusters.setID(0x1002);
    REQUIRE(cl0.getObjectID().collectionID == 0x1001);
    REQUIRE(other0.getObjectID().collectionID == 0x1002);

    matches.create().setCluster(cl0);
    matches.create().setCluster(cl1);
    REQUIRE_NOTHROW(eicrecon::requireSameCollection(matches, get_cluster, clusters, "test"));
    REQUIRE_THROWS_AS(eicrecon::requireSameCollection(matches, get_cluster, other_clusters, "test"),
                      std::runtime_error);

    matches.create().setCluster(other0);
    REQUIRE_THROWS_AS(eicrecon::requireSameCollection(matches, get_cluster, clusters, "test"),
                      std::runtime_error);
  }

  SECTION("subset collections: membership check") {
    clusters.setID(0x1001);
    edm4eic::ClusterCollection subset;
    subset.setSubsetCollection();
    subset.setID(0x1003);
    subset.push_back(cl1);

    matches.create().setCluster(cl1);
    REQUIRE_NOTHROW(eicrecon::requireSameCollection(matches, get_cluster, subset, "test"));

    matches.create().setCluster(cl0);
    REQUIRE_THROWS_AS(eicrecon::requireSameCollection(matches, get_cluster, subset, "test"),
                      std::runtime_error);
  }
}
