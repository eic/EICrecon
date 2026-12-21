// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#include <algorithms/logger.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <edm4eic/Cov4f.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4eic/VertexCollection.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/Vector4f.h>
#include <podio/RelationRange.h>
#include <cstddef>
#include <optional>

#include "algorithms/tracking/EventT0FromVertex.h"
#include "algorithms/tracking/EventT0FromVertexConfig.h"

using Catch::Approx;
using eicrecon::EventT0FromVertex;
using eicrecon::EventT0FromVertexConfig;

namespace {

EventT0FromVertexConfig testConfig() {
  EventT0FromVertexConfig cfg;
  cfg.timeOffset              = 0.010 * edm4eic::unit::ns;
  cfg.timeVsZSlope            = -0.003 * edm4eic::unit::ns / edm4eic::unit::mm;
  cfg.zReference              = 5.0 * edm4eic::unit::mm;
  cfg.intrinsicTimeResolution = 0.020 * edm4eic::unit::ns;
  return cfg;
}

/// Add a vertex with nPart associated particles and a given chi2/ndf
edm4eic::MutableVertex addVertex(edm4eic::VertexCollection& vertices,
                                 edm4eic::ReconstructedParticleCollection& parts, float z,
                                 std::size_t nPart, float chi2, float ndf) {
  auto vtx = vertices.create();
  vtx.setType(1);
  vtx.setChi2(chi2);
  vtx.setNdf(ndf);
  // pass-1 vertex time is meaningless; give it a value that must not leak through
  vtx.setPosition(edm4hep::Vector4f{0.1F, -0.2F, z, 123.F});
  edm4eic::Cov4f cov;
  cov.xx = 0.01F;
  cov.yy = 0.02F;
  cov.zz = 0.04F; // sigma_z = 0.2 mm
  cov.tt = 99.F;
  cov.xz = 0.001F;
  cov.yz = -0.002F;
  cov.xt = 7.F;
  cov.yt = 7.F;
  cov.zt = 7.F;
  vtx.setPositionError(cov);
  for (std::size_t i = 0; i < nPart; ++i) {
    vtx.addToAssociatedParticles(parts.create());
  }
  return vtx;
}

} // namespace

TEST_CASE("EventT0FromVertex computes t0 and its uncertainty from z", "[EventT0FromVertex]") {
  EventT0FromVertex algo("EventT0FromVertex");
  algo.level(algorithms::LogLevel::kDebug);
  const auto cfg = testConfig();
  algo.applyConfig(cfg);
  algo.init();

  edm4eic::ReconstructedParticleCollection parts;
  edm4eic::VertexCollection vertices;
  addVertex(vertices, parts, 25.F, 3, 2.F, 2.F);

  edm4eic::VertexCollection eventT0s;
  algo.process({&vertices}, {&eventT0s});

  REQUIRE(eventT0s.size() == 1);
  const auto t0 = eventT0s[0];
  // t0 = 0.010 ns - 0.003 ns/mm * (25 mm - 5 mm) = -0.050 ns
  CHECK(t0.getPosition().t == Approx(-0.050).margin(1e-6));
  // sigma^2 = 0.020^2 + 0.003^2 * 0.04 = 4.0e-4 + 3.6e-7 ns^2
  const auto& cov = t0.getPositionError();
  CHECK(cov.tt == Approx(4.0e-4 + 3.6e-7).epsilon(1e-5));
  CHECK(cov.zt == Approx(-0.003 * 0.04).epsilon(1e-5));
  CHECK(cov.xt == Approx(-0.003 * 0.001).epsilon(1e-5));
  CHECK(cov.yt == Approx(-0.003 * -0.002).epsilon(1e-5));
  // spatial part copied
  CHECK(t0.getPosition().x == Approx(0.1F));
  CHECK(t0.getPosition().y == Approx(-0.2F));
  CHECK(t0.getPosition().z == Approx(25.F));
  CHECK(cov.xx == Approx(0.01F));
  CHECK(cov.yy == Approx(0.02F));
  CHECK(cov.zz == Approx(0.04F));
  CHECK(cov.xz == Approx(0.001F));
  CHECK(cov.yz == Approx(-0.002F));
  CHECK(t0.getAssociatedParticles().size() == 3);
  CHECK(t0.getChi2() == Approx(2.F));
  CHECK(t0.getNdf() == Approx(2.F));
}

TEST_CASE("EventT0FromVertex selects the primary vertex deterministically", "[EventT0FromVertex]") {
  edm4eic::ReconstructedParticleCollection parts;

  SECTION("most associated particles wins") {
    edm4eic::VertexCollection vertices;
    addVertex(vertices, parts, -10.F, 2, 1.F, 2.F);
    addVertex(vertices, parts, 20.F, 5, 50.F, 2.F);
    addVertex(vertices, parts, 30.F, 4, 1.F, 2.F);
    CHECK(EventT0FromVertex::selectPrimary(vertices) == 1);
  }

  SECTION("equal particle counts: lowest chi2/ndf wins") {
    edm4eic::VertexCollection vertices;
    addVertex(vertices, parts, -10.F, 4, 8.F, 2.F); // 4
    addVertex(vertices, parts, 20.F, 4, 9.F, 6.F);  // 1.5
    addVertex(vertices, parts, 30.F, 4, 3.F, 1.F);  // 3
    addVertex(vertices, parts, 40.F, 4, 0.F, 0.F);  // invalid ndf, ranks last
    CHECK(EventT0FromVertex::selectPrimary(vertices) == 1);
  }

  SECTION("full tie: lowest index wins") {
    edm4eic::VertexCollection vertices;
    addVertex(vertices, parts, -10.F, 3, 2.F, 2.F);
    addVertex(vertices, parts, 20.F, 3, 2.F, 2.F);
    CHECK(EventT0FromVertex::selectPrimary(vertices) == 0);
  }

  SECTION("all ndf invalid: lowest index wins") {
    edm4eic::VertexCollection vertices;
    addVertex(vertices, parts, -10.F, 0, 0.F, 0.F);
    addVertex(vertices, parts, 20.F, 0, 0.F, 0.F);
    CHECK(EventT0FromVertex::selectPrimary(vertices) == 0);
  }

  SECTION("the output uses the selected vertex") {
    EventT0FromVertex algo("EventT0FromVertex");
    algo.applyConfig(testConfig());
    algo.init();
    edm4eic::VertexCollection vertices;
    addVertex(vertices, parts, -10.F, 2, 1.F, 2.F);
    addVertex(vertices, parts, 20.F, 5, 1.F, 2.F);
    edm4eic::VertexCollection eventT0s;
    algo.process({&vertices}, {&eventT0s});
    REQUIRE(eventT0s.size() == 1);
    CHECK(eventT0s[0].getPosition().z == Approx(20.F));
    CHECK(eventT0s[0].getPosition().t == Approx(0.010 - 0.003 * 15.).margin(1e-6));
  }
}

TEST_CASE("EventT0FromVertex gives no t0 without vertices", "[EventT0FromVertex]") {
  EventT0FromVertex algo("EventT0FromVertex");
  algo.applyConfig(testConfig());
  algo.init();

  edm4eic::VertexCollection vertices;
  edm4eic::VertexCollection eventT0s;
  algo.process({&vertices}, {&eventT0s});
  CHECK(eventT0s.empty());
  CHECK(!EventT0FromVertex::selectPrimary(vertices).has_value());
}
