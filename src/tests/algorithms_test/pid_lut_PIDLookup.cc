// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2023, Dmitry Kalinkin

#include <algorithms/logger.h>
#include <catch2/catch_test_macros.hpp>
#include <edm4eic/Cov4f.h>
#include <edm4eic/MCRecoParticleAssociationCollection.h>
#include <edm4eic/MCRecoParticleLinkCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4hep/EventHeaderCollection.h>
#include <edm4hep/MCParticleCollection.h>
#include <edm4hep/ParticleIDCollection.h>
#include <edm4hep/Vector3d.h>
#include <edm4hep/Vector3f.h>
#include <podio/detail/Link.h>
#include <spdlog/common.h>
#include <cmath>
#include <cstddef>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "algorithms/pid_lut/PIDLookup.h"
#include "algorithms/pid_lut/PIDLookupConfig.h"

using eicrecon::PIDLookup;
using eicrecon::PIDLookupConfig;

TEST_CASE("particles acquire PID", "[PIDLookup]") {
  PIDLookup algo("test");

  PIDLookupConfig cfg{
      .filename                    = "/dev/null",
      .system                      = "MockTracker_ID",
      .pdg_values                  = {11},
      .charge_values               = {1},
      .momentum_edges              = {0., 1., 2.},
      .polar_edges                 = {0., M_PI},
      .azimuthal_binning           = {0., 2 * M_PI, 2 * M_PI}, // lower, upper, step
      .momentum_bin_centers_in_lut = true,
      .polar_bin_centers_in_lut    = true,
      .use_radians                 = true,
  };

  SECTION("single hit with couple contributions") {
    algo.level(algorithms::LogLevel(spdlog::level::trace));
    algo.applyConfig(cfg);
    algo.init();

    auto headers = std::make_unique<edm4hep::EventHeaderCollection>();
    auto header  = headers->create(1, 1, 12345678, 1.0);

    auto parts_in = std::make_unique<edm4eic::ReconstructedParticleCollection>();
    auto mcparts  = std::make_unique<edm4hep::MCParticleCollection>();
    edm4eic::MCRecoParticleLinkCollection links_in;

    parts_in->create(0,                                // std::int32_t type
                     0.5,                              // float energy
                     edm4hep::Vector3f({0.5, 0., 0.}), // edm4hep::Vector3f momentum
                     edm4hep::Vector3f({0., 0., 0.}),  // edm4hep::Vector3f referencePoint
                     1.,                               // float charge
                     0.,                               // float mass
                     0.,                               // float goodnessOfPID
                     edm4eic::Cov4f(),                 // edm4eic::Cov4f covMatrix
                     0                                 // std::int32_t PDG
    );
    mcparts->create(11,                  // std::int32_t PDG
                    0,                   // std::int32_t generatorStatus
                    0,                   // std::int32_t simulatorStatus
                    0.,                  // float charge
                    0.,                  // float time
                    0.,                  // double mass
                    edm4hep::Vector3d(), // edm4hep::Vector3d vertex
                    edm4hep::Vector3d(), // edm4hep::Vector3d endpoint
                    edm4hep::Vector3d(), // edm4hep::Vector3d momentum
                    edm4hep::Vector3d(), // edm4hep::Vector3d momentumAtEndpoint
                    9                    // int32_t helicity (9 if unset)
    );

    // Link without a particle, for hits without truth; not used for the lookup, but propagated
    auto link_without_particle = links_in.create();
    link_without_particle.setFrom((*parts_in)[0]);
    link_without_particle.setWeight(1.F);

    auto link_in = links_in.create();
    link_in.setFrom((*parts_in)[0]);
    link_in.setTo((*mcparts)[0]);
    link_in.setWeight(0.F);

    auto parts_out   = std::make_unique<edm4eic::ReconstructedParticleCollection>();
    auto assocs_out  = std::make_unique<edm4eic::MCRecoParticleAssociationCollection>();
    auto partids_out = std::make_unique<edm4hep::ParticleIDCollection>();
    edm4eic::MCRecoParticleLinkCollection links_out;
    algo.process({headers.get(), parts_in.get(), &links_in},
                 {parts_out.get(), &links_out, assocs_out.get(), partids_out.get()});

    REQUIRE((*parts_in).size() == (*parts_out).size());
    REQUIRE(links_in.size() == (*assocs_out).size());
    REQUIRE(
        (*partids_out).empty()); // Since our table is empty, there will not be a successful lookup

    // Verify that links were created and match the associations
    REQUIRE(links_out.size() == (*assocs_out).size());
    for (size_t i = 0; i < links_out.size(); ++i) {
      REQUIRE(links_out[i].getFrom() == (*assocs_out)[i].getRec());
      REQUIRE(links_out[i].getTo() == (*assocs_out)[i].getSim());
      REQUIRE(links_out[i].getWeight() == (*assocs_out)[i].getWeight());
    }
  }
}
