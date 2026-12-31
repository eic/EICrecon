// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#include <catch2/catch_test_macros.hpp>
#include <edm4eic/MCRecoParticleAssociationCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4eic/TruthinessCollection.h>
#include <edm4hep/MCParticleCollection.h>
#include <podio/RelationRange.h>

#include "algorithms/reco/Truthiness.h"

TEST_CASE("Truthiness ignores associations without a particle", "[Truthiness]") {
  edm4hep::MCParticleCollection mcparts;
  mcparts.create();
  edm4eic::ReconstructedParticleCollection parts;
  parts.create();
  parts.create(); // only has hits without truth

  edm4eic::MCRecoParticleAssociationCollection assocs;
  auto assoc = assocs.create();
  assoc.setRec(parts[0]);
  assoc.setSim(mcparts[0]);
  assoc.setWeight(0.5F);
  for (const auto& part : parts) {
    auto assoc_without_particle = assocs.create();
    assoc_without_particle.setRec(part);
    assoc_without_particle.setWeight(0.5F);
  }

  edm4eic::TruthinessCollection truthiness;
  eicrecon::Truthiness algo("Truthiness");
  algo.init();
  algo.process({&mcparts, &parts, &assocs}, {&truthiness});

  REQUIRE(truthiness.size() == 1);
  CHECK(truthiness[0].getAssociations().size() == 1);
  CHECK(truthiness[0].getAssociationContributions().size() == 1);
  REQUIRE(truthiness[0].getUnassociatedRecoParticles().size() == 1);
  CHECK(truthiness[0].getUnassociatedRecoParticles(0) == parts[1]);
}
