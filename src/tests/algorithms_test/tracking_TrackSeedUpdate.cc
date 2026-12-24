// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#include <Evaluator/DD4hepUnits.h>
#include <algorithms/logger.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <edm4eic/Cov4f.h>
#include <edm4eic/Cov6f.h>
#include <edm4eic/MCRecoTrackParticleLinkCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4eic/TrackCollection.h>
#include <edm4eic/TrackParametersCollection.h>
#include <edm4eic/TrackSeedCollection.h>
#include <edm4eic/TrackerHitCollection.h>
#include <edm4eic/TrajectoryCollection.h>
#include <edm4eic/VertexCollection.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/MCParticleCollection.h>
#include <edm4hep/Vector2f.h>
#include <edm4hep/Vector3f.h>
#include <edm4hep/Vector4f.h>
#include <podio/ObjectID.h>
#include <podio/RelationRange.h>
#include <podio/detail/Link.h>
#include <array>
#include <cmath>
#include <cstddef>
#include <deque>
#include <memory>
#include <numbers>
#include <optional>

#include "algorithms/tracking/TrackSeedUpdate.h"
#include "algorithms/tracking/TrackSeedUpdateConfig.h"

using Catch::Approx;
using eicrecon::TrackSeedUpdate;
using eicrecon::TrackSeedUpdateConfig;

namespace {

constexpr double c_light =
    dd4hep::c_light / (dd4hep::mm / dd4hep::ns) * (edm4eic::unit::mm / edm4eic::unit::ns);
constexpr double m_pion = 0.1395701 * edm4eic::unit::GeV;

/// Pass-1 event: tracks with trajectories, perigee parameters and seeds
struct PassOneEvent {
  edm4eic::TrackerHitCollection hits;
  edm4eic::TrackParametersCollection seedParams;
  edm4eic::TrackSeedCollection seeds;
  edm4eic::TrackParametersCollection trackParams;
  edm4eic::TrajectoryCollection trajectories;
  edm4eic::TrackCollection tracks;

  PassOneEvent() {
    // Distinct collection IDs, as in a frame
    hits.setID(1);
    seedParams.setID(2);
    seeds.setID(3);
    trackParams.setID(4);
    trajectories.setID(5);
    tracks.setID(6);
  }

  /// Track with perigee parameters (phi, theta, q/p) at the perigee point
  /// (0, 0, z), time t, PDG hypothesis pdg
  edm4eic::MutableTrack addTrack(float phi, float theta, float qOverP, float z, float t,
                                 int pdg = 211) {
    auto seed_par = seedParams.create();
    seed_par.setType(-1);
    auto seed = seeds.create();
    seed.setQuality(0.5F);
    seed.setParams(seed_par);
    for (int i = 0; i < 3; ++i) {
      seed.addToHits(hits.create());
    }

    auto par = trackParams.create();
    par.setType(0);
    par.setSurface(0);
    par.setLoc({0.01F * edm4eic::unit::mm, z});
    par.setPhi(phi);
    par.setTheta(theta);
    par.setQOverP(qOverP);
    par.setTime(t);
    par.setPdg(0);
    edm4eic::Cov6f cov;
    for (unsigned i = 0; i < 6; ++i) {
      for (unsigned j = 0; j <= i; ++j) {
        // distinct, recognizable values: 1e-3 * (10 i + j + 1)
        cov(i, j) = 1e-3F * static_cast<float>(10 * i + j + 1);
      }
    }
    par.setCovariance(cov);

    auto traj = trajectories.create();
    traj.setSeed(seed);
    traj.addToTrackParameters(par);

    auto trk = tracks.create();
    trk.setType(0);
    trk.setPosition({0.F, 0.F, z});
    trk.setTime(t);
    trk.setCharge(qOverP > 0 ? 1.F : -1.F);
    trk.setPdg(pdg);
    trk.setTrajectory(traj);
    return trk;
  }
};

struct Outputs {
  edm4eic::TrackSeedCollection seeds;
  edm4eic::TrackParametersCollection params;
};

void configure(TrackSeedUpdate& algo, const TrackSeedUpdateConfig& cfg) {
  algo.level(algorithms::LogLevel::kTrace);
  algo.applyConfig(cfg);
  algo.init();
}

edm4eic::MutableVertex addT0Vertex(edm4eic::VertexCollection& vertices,
                                   edm4eic::ReconstructedParticleCollection& parts, float z,
                                   float t0, float varT0, std::size_t nPart, float chi2 = 1.F,
                                   float ndf = 1.F) {
  auto vtx = vertices.create();
  vtx.setChi2(chi2);
  vtx.setNdf(ndf);
  vtx.setPosition(edm4hep::Vector4f{0.F, 0.F, z, t0});
  edm4eic::Cov4f cov;
  cov.zz = 0.01F;
  cov.tt = varT0;
  cov.zt = 1e-4F;
  vtx.setPositionError(cov);
  for (std::size_t i = 0; i < nPart; ++i) {
    vtx.addToAssociatedParticles(parts.create());
  }
  return vtx;
}

} // namespace

TEST_CASE("TrackSeedUpdate copies the track parameters", "[TrackSeedUpdate]") {
  TrackSeedUpdateConfig cfg;
  cfg.covarianceInflation = 4.F;
  TrackSeedUpdate algo("TrackSeedUpdate");
  configure(algo, cfg);

  PassOneEvent ev;
  const float phi    = 0.3F;
  const float theta  = 1.2F;
  const float qOverP = -0.5F / edm4eic::unit::GeV;
  const float t      = 0.7F * edm4eic::unit::ns;
  ev.addTrack(phi, theta, qOverP, 2.F * edm4eic::unit::mm, t);

  Outputs out;
  algo.process({&ev.tracks, nullptr, nullptr, nullptr}, {&out.seeds, &out.params});

  REQUIRE(out.seeds.size() == 1);
  REQUIRE(out.params.size() == 1);
  const auto seed = out.seeds[0];
  const auto par  = seed.getParams();
  REQUIRE(par.isAvailable());
  REQUIRE(par.getObjectID() == out.params[0].getObjectID());

  const auto in = ev.trackParams[0];
  CHECK(par.getType() == -1);
  CHECK(par.getSurface() == in.getSurface());
  CHECK(par.getLoc().a == in.getLoc().a);
  CHECK(par.getLoc().b == in.getLoc().b);
  CHECK(par.getPhi() == phi);
  CHECK(par.getTheta() == theta);
  CHECK(par.getQOverP() == qOverP);
  // No t0: the track time, with an open, uncorrelated time uncertainty
  CHECK(par.getTime() == t);
  // No PID input: the track PDG
  CHECK(par.getPdg() == 211);

  const auto& cin  = in.getCovariance();
  const auto& cout = par.getCovariance();
  for (unsigned i = 0; i < 5; ++i) {
    for (unsigned j = 0; j <= i; ++j) {
      CHECK(cout(i, j) == Approx(4. * cin(i, j)));
    }
    CHECK(cout(5, i) == 0.F);
  }
  CHECK(cout(5, 5) == Approx(2000. * 2000.));

  // Perigee at the origin, as the parameters are; hits and quality of the original seed
  CHECK(seed.getPerigee().x == 0.F);
  CHECK(seed.getPerigee().y == 0.F);
  CHECK(seed.getPerigee().z == 0.F);
  CHECK(seed.getQuality() == 0.5F);
  REQUIRE(seed.getHits().size() == 3);
  for (std::size_t i = 0; i < 3; ++i) {
    CHECK(seed.getHits()[i].getObjectID() == ev.seeds[0].getHits()[i].getObjectID());
  }
}

TEST_CASE("TrackSeedUpdate uses a fixed time error without t0", "[TrackSeedUpdate]") {
  TrackSeedUpdateConfig cfg;
  cfg.timeErrorWithoutT0 = 10.F * edm4eic::unit::ns;
  TrackSeedUpdate algo("TrackSeedUpdate");
  configure(algo, cfg);

  PassOneEvent ev;
  ev.addTrack(0.F, 1.F, 1.F, 0.F, 0.25F * edm4eic::unit::ns);

  // An empty vertex collection gives no t0
  edm4eic::VertexCollection vertices;
  Outputs out;
  algo.process({&ev.tracks, &vertices, nullptr, nullptr}, {&out.seeds, &out.params});

  REQUIRE(out.params.size() == 1);
  const auto cov = out.params[0].getCovariance();
  CHECK(out.params[0].getTime() == 0.25F * edm4eic::unit::ns);
  CHECK(cov(5, 5) == Approx(100.));
  for (unsigned i = 0; i < 5; ++i) {
    CHECK(cov(5, i) == 0.F);
  }
}

TEST_CASE("TrackSeedUpdate keeps the track time variance only if the PDG is unchanged",
          "[TrackSeedUpdate]") {
  TrackSeedUpdateConfig cfg;
  cfg.covarianceInflation   = 4.F;
  cfg.keepTrackTimeVariance = true;

  PassOneEvent ev;
  ev.addTrack(0.F, 1.F, 1.F, 0.F, 0.25F * edm4eic::unit::ns, 211);
  const auto cin = ev.trackParams[0].getCovariance();

  SECTION("unchanged PDG: inflated track time variance and correlations") {
    TrackSeedUpdate algo("TrackSeedUpdate");
    configure(algo, cfg);
    Outputs out;
    algo.process({&ev.tracks, nullptr, nullptr, nullptr}, {&out.seeds, &out.params});
    REQUIRE(out.params.size() == 1);
    const auto cov = out.params[0].getCovariance();
    for (unsigned i = 0; i < 6; ++i) {
      CHECK(cov(5, i) == Approx(4. * cin(5, i)));
    }
  }

  SECTION("changed PDG: open time") {
    cfg.defaultPdg = 321;
    TrackSeedUpdate algo("TrackSeedUpdate");
    configure(algo, cfg);
    Outputs out;
    algo.process({&ev.tracks, nullptr, nullptr, nullptr}, {&out.seeds, &out.params});
    REQUIRE(out.params.size() == 1);
    CHECK(out.params[0].getPdg() == 321);
    const auto cov = out.params[0].getCovariance();
    CHECK(out.params[0].getTime() == 0.25F * edm4eic::unit::ns);
    CHECK(cov(5, 5) == Approx(2000. * 2000.));
    for (unsigned i = 0; i < 5; ++i) {
      CHECK(cov(5, i) == 0.F);
    }
  }
}

TEST_CASE("TrackSeedUpdate requires a positive time error without t0", "[TrackSeedUpdate]") {
  TrackSeedUpdateConfig cfg;
  cfg.timeErrorWithoutT0 = 0.F;
  TrackSeedUpdate algo("TrackSeedUpdate");
  algo.applyConfig(cfg);
  CHECK_THROWS(algo.init());
}

TEST_CASE("TrackSeedUpdate applies the event t0", "[TrackSeedUpdate]") {
  PassOneEvent ev;
  const float theta  = std::numbers::pi_v<float> / 4;
  const float zTrack = 12.F * edm4eic::unit::mm;
  ev.addTrack(0.F, theta, 1.F / edm4eic::unit::GeV, zTrack, 0.F);

  edm4eic::ReconstructedParticleCollection parts;
  edm4eic::VertexCollection vertices;
  const float zVertex = 2.F * edm4eic::unit::mm;
  const float t0      = -0.04F * edm4eic::unit::ns;
  const float varT0   = 0.023F * 0.023F * edm4eic::unit::ns * edm4eic::unit::ns;
  // Ranking: the vertex with more particles carries t0
  addT0Vertex(vertices, parts, 50.F, 9.F, 1.F, 1);
  addT0Vertex(vertices, parts, zVertex, t0, varT0, 3);

  SECTION("ignored by default: open time") {
    TrackSeedUpdateConfig cfg;
    TrackSeedUpdate algo("TrackSeedUpdate");
    configure(algo, cfg);
    Outputs out;
    algo.process({&ev.tracks, &vertices, nullptr, nullptr}, {&out.seeds, &out.params});

    REQUIRE(out.params.size() == 1);
    CHECK(out.params[0].getTime() == 0.F);
    CHECK(out.params[0].getCovariance()(5, 5) == Approx(2000. * 2000.));
  }

  SECTION("at the vertex") {
    TrackSeedUpdateConfig cfg;
    cfg.useEventT0           = true;
    cfg.propagateT0ToPerigee = false;
    TrackSeedUpdate algo("TrackSeedUpdate");
    configure(algo, cfg);
    Outputs out;
    algo.process({&ev.tracks, &vertices, nullptr, nullptr}, {&out.seeds, &out.params});

    REQUIRE(out.params.size() == 1);
    const auto cov = out.params[0].getCovariance();
    CHECK(out.params[0].getTime() == Approx(t0));
    CHECK(cov(5, 5) == Approx(varT0));
    for (unsigned i = 0; i < 5; ++i) {
      CHECK(cov(5, i) == 0.F);
    }
  }

  SECTION("propagated to the perigee") {
    TrackSeedUpdateConfig cfg;
    cfg.useEventT0           = true;
    cfg.propagateT0ToPerigee = true;
    TrackSeedUpdate algo("TrackSeedUpdate");
    configure(algo, cfg);
    Outputs out;
    algo.process({&ev.tracks, &vertices, nullptr, nullptr}, {&out.seeds, &out.params});

    REQUIRE(out.params.size() == 1);
    // Path along the direction (sin theta, 0, cos theta) from the vertex to the perigee point;
    // pion velocity at p = 1 GeV
    const double path = (zTrack - zVertex) * std::cos(theta);
    const double p    = 1. * edm4eic::unit::GeV;
    const double beta = p / std::hypot(p, m_pion);
    CHECK(out.params[0].getTime() == Approx(t0 + path / (beta * c_light)).margin(1e-6));
    CHECK(out.params[0].getCovariance()(5, 5) == Approx(varT0));
  }
}

TEST_CASE("TrackSeedUpdate selects the t0 vertex deterministically", "[TrackSeedUpdate]") {
  edm4eic::ReconstructedParticleCollection parts;
  edm4eic::VertexCollection vertices;
  CHECK_FALSE(TrackSeedUpdate::selectEventT0Vertex(vertices).has_value());

  addT0Vertex(vertices, parts, 0.F, 0.F, 1.F, 2, 4.F, 2.F); // 0: 2 particles, chi2/ndf 2
  addT0Vertex(vertices, parts, 0.F, 0.F, 1.F, 3, 9.F, 0.F); // 1: 3 particles, ndf 0
  addT0Vertex(vertices, parts, 0.F, 0.F, 1.F, 3, 3.F, 1.F); // 2: 3 particles, chi2/ndf 3
  addT0Vertex(vertices, parts, 0.F, 0.F, 1.F, 3, 2.F, 1.F); // 3: 3 particles, chi2/ndf 2
  addT0Vertex(vertices, parts, 0.F, 0.F, 1.F, 3, 4.F, 2.F); // 4: same as 3
  REQUIRE(TrackSeedUpdate::selectEventT0Vertex(vertices) == std::optional<std::size_t>{3});
}

TEST_CASE("TrackSeedUpdate takes the PDG from the PID inputs", "[TrackSeedUpdate]") {
  PassOneEvent ev;
  ev.addTrack(0.F, 1.F, 1.F, 0.F, 0.F, 211); // 0: no PID
  ev.addTrack(1.F, 1.F, 1.F, 0.F, 0.F, 211); // 1: kaon from reco PID
  ev.addTrack(2.F, 1.F, 1.F, 0.F, 0.F, 211); // 2: reco particle without PID (PDG 0)

  edm4eic::ReconstructedParticleCollection parts;
  parts.setID(10);
  auto kaon = parts.create();
  kaon.setPDG(-321);
  kaon.addToTracks(ev.tracks[1]);
  auto unidentified = parts.create();
  unidentified.setPDG(0);
  unidentified.addToTracks(ev.tracks[2]);

  edm4hep::MCParticleCollection mcparts;
  mcparts.setID(11);
  auto mc_proton = mcparts.create();
  mc_proton.setPDG(2212);
  auto mc_muon = mcparts.create();
  mc_muon.setPDG(-13);
  edm4eic::MCRecoTrackParticleLinkCollection links;
  links.setID(12);
  auto link0 = links.create(); // track 0: muon with the larger weight
  link0.setFrom(ev.tracks[0]);
  link0.setTo(mc_proton);
  link0.setWeight(0.4F);
  auto link1 = links.create();
  link1.setFrom(ev.tracks[0]);
  link1.setTo(mc_muon);
  link1.setWeight(0.6F);
  auto link2 = links.create(); // track 1: proton
  link2.setFrom(ev.tracks[1]);
  link2.setTo(mc_proton);
  link2.setWeight(1.F);

  auto pdgs = [&](const TrackSeedUpdateConfig& cfg, bool withParts, bool withLinks) {
    TrackSeedUpdate algo("TrackSeedUpdate");
    configure(algo, cfg);
    Outputs out;
    algo.process({&ev.tracks, nullptr, withParts ? &parts : nullptr, withLinks ? &links : nullptr},
                 {&out.seeds, &out.params});
    REQUIRE(out.params.size() == 3);
    return std::array<int, 3>{out.params[0].getPdg(), out.params[1].getPdg(),
                              out.params[2].getPdg()};
  };

  SECTION("reconstructed PID, fallback to the track PDG") {
    TrackSeedUpdateConfig cfg;
    CHECK(pdgs(cfg, true, true) == std::array<int, 3>{211, 321, 211});
  }

  SECTION("reconstructed PID, fallback to defaultPdg") {
    TrackSeedUpdateConfig cfg;
    cfg.defaultPdg = 11;
    CHECK(pdgs(cfg, true, false) == std::array<int, 3>{11, 321, 11});
  }

  SECTION("missing PID input") {
    TrackSeedUpdateConfig cfg;
    CHECK(pdgs(cfg, false, false) == std::array<int, 3>{211, 211, 211});
    cfg.defaultPdg = 2212;
    CHECK(pdgs(cfg, false, false) == std::array<int, 3>{2212, 2212, 2212});
  }

  SECTION("truth PID takes precedence when enabled") {
    TrackSeedUpdateConfig cfg;
    cfg.useTruthPID = true;
    CHECK(pdgs(cfg, true, true) == std::array<int, 3>{13, 2212, 211});
    // Without links, back to reconstructed PID
    CHECK(pdgs(cfg, true, false) == std::array<int, 3>{211, 321, 211});
  }
}

TEST_CASE("TrackSeedUpdate handles empty and incomplete input", "[TrackSeedUpdate]") {
  TrackSeedUpdateConfig cfg;
  TrackSeedUpdate algo("TrackSeedUpdate");
  configure(algo, cfg);

  SECTION("no tracks") {
    edm4eic::TrackCollection tracks;
    edm4eic::VertexCollection vertices;
    edm4eic::ReconstructedParticleCollection parts;
    edm4eic::MCRecoTrackParticleLinkCollection links;
    Outputs out;
    algo.process({&tracks, &vertices, &parts, &links}, {&out.seeds, &out.params});
    CHECK(out.seeds.empty());
    CHECK(out.params.empty());
  }

  SECTION("tracks without trajectory or perigee parameters are skipped") {
    PassOneEvent ev;
    ev.tracks.create();                                         // no trajectory
    ev.tracks.create().setTrajectory(ev.trajectories.create()); // no parameters
    {
      // only parameters that are not the track head (type 0)
      auto traj = ev.trajectories.create();
      auto pars = ev.trackParams.create();
      pars.setType(1);
      traj.addToTrackParameters(pars);
      ev.tracks.create().setTrajectory(traj);
    }
    ev.addTrack(0.F, 1.F, 1.F, 0.F, 0.F);
    Outputs out;
    algo.process({&ev.tracks, nullptr, nullptr, nullptr}, {&out.seeds, &out.params});
    REQUIRE(out.seeds.size() == 1);
    CHECK(out.params.size() == 1);
    CHECK(out.params[0].getPhi() == 0.F);
  }

  SECTION("the track head is used when other parameters come first") {
    PassOneEvent ev;
    auto trk  = ev.addTrack(0.5F, 1.F, 1.F, 0.F, 0.F);
    auto traj = ev.trajectories.create();
    auto pars = ev.trackParams.create();
    pars.setType(1);
    pars.setPhi(2.F);
    traj.addToTrackParameters(pars);
    traj.addToTrackParameters(ev.trackParams[0]);
    trk.setTrajectory(traj);
    Outputs out;
    algo.process({&ev.tracks, nullptr, nullptr, nullptr}, {&out.seeds, &out.params});
    REQUIRE(out.params.size() == 1);
    CHECK(out.params[0].getPhi() == 0.5F);
  }

  SECTION("trajectory without seed gives a seed without hits") {
    PassOneEvent ev;
    auto trk  = ev.addTrack(0.F, 1.F, 1.F, 0.F, 0.F);
    auto traj = ev.trajectories.create();
    traj.addToTrackParameters(ev.trackParams[0]);
    trk.setTrajectory(traj);
    Outputs out;
    algo.process({&ev.tracks, nullptr, nullptr, nullptr}, {&out.seeds, &out.params});
    REQUIRE(out.seeds.size() == 1);
    CHECK(out.seeds[0].getHits().empty());
    CHECK(out.seeds[0].getQuality() == 0.F);
  }
}
