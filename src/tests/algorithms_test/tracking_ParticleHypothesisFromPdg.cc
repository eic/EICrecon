// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#include <Acts/Definitions/ParticleData.hpp>
#include <Acts/Definitions/PdgParticle.hpp>
#include <Acts/Definitions/Units.hpp>
#include <Acts/EventData/ParticleHypothesis.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <limits>
#include <optional>

#include "algorithms/tracking/ParticleHypothesisFromPdg.h"

using eicrecon::particleHypothesisFromPdg;

TEST_CASE("particleHypothesisFromPdg maps supported species with the sign dropped",
          "[ParticleHypothesisFromPdg]") {
  const int abs_pdg = GENERATE(11, 13, 211, 321, 2212);
  const int sign    = GENERATE(1, -1);
  const int pdg     = sign * abs_pdg;
  CAPTURE(pdg);

  const auto hypothesis = particleHypothesisFromPdg(pdg);
  REQUIRE(hypothesis.has_value());
  CHECK(static_cast<int>(hypothesis->absolutePdg()) == abs_pdg);
  CHECK(hypothesis->absoluteCharge() == Catch::Approx(1.0));
  const auto abs_particle = static_cast<Acts::PdgParticle>(abs_pdg);
  CHECK(hypothesis->mass() == Catch::Approx(Acts::findMass(abs_particle).value()));

  // The charge sign comes from q/p, not from the PDG sign
  const double qOverP = 0.5 / Acts::UnitConstants::GeV;
  CHECK(hypothesis->extractCharge(qOverP) == Catch::Approx(1.0));
  CHECK(hypothesis->extractCharge(-qOverP) == Catch::Approx(-1.0));
  CHECK(hypothesis->extractMomentum(-qOverP) == Catch::Approx(2.0 * Acts::UnitConstants::GeV));
}

TEST_CASE("particleHypothesisFromPdg matches the Acts named hypotheses",
          "[ParticleHypothesisFromPdg]") {
  CHECK(particleHypothesisFromPdg(11) == Acts::ParticleHypothesis::electron());
  CHECK(particleHypothesisFromPdg(-13) == Acts::ParticleHypothesis::muon());
  CHECK(particleHypothesisFromPdg(211) == Acts::ParticleHypothesis::pion());
  CHECK(particleHypothesisFromPdg(-321) == Acts::ParticleHypothesis::kaon());
  CHECK(particleHypothesisFromPdg(2212) == Acts::ParticleHypothesis::proton());
}

TEST_CASE("particleHypothesisFromPdg rejects missing and unsupported codes",
          "[ParticleHypothesisFromPdg]") {
  const int pdg = GENERATE(0,                               // no hypothesis
                           22, 111, 2112, -2112, 3122, 310, // neutral
                           15, -15, 411, 521, 3222,         // short-lived charged
                           1000010020, 1000010030,          // deuteron, triton
                           1000020030, 1000020040,          // 3He, 4He (|q| = 2)
                           12345, std::numeric_limits<int>::min(), std::numeric_limits<int>::max());
  CAPTURE(pdg);
  CHECK_FALSE(particleHypothesisFromPdg(pdg).has_value());
}
