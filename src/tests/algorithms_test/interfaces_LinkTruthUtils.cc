// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#include <catch2/catch_test_macros.hpp>
#include <edm4hep/CaloHitContributionCollection.h>
#include <edm4hep/MCParticle.h>
#include <edm4hep/MCParticleCollection.h>
#include <podio/ObjectID.h>
#include <podio/RelationRange.h>
#include <algorithm>
#include <cstdlib>
#include <vector>

#include "algorithms/interfaces/LinkTruthUtils.h"

namespace {

// Verbatim copy of the original (vector-based) implementation of primaryFrom(),
// used as a reference to check that the rewritten walk is equivalent.
edm4hep::MCParticle legacyPrimaryFrom(const edm4hep::CaloHitContribution& contrib,
                                      const std::vector<int>& promptDecayPDGs) {
  edm4hep::MCParticle current = contrib.getParticle();
  if (!current.isAvailable()) {
    return current;
  }

  const edm4hep::MCParticle original = current;
  std::vector<edm4hep::MCParticle> chain{current};
  while (current.getGeneratorStatus() == 0 && current.parents_size() > 0) {
    const auto parent = current.getParents(0);
    if (!parent.isAvailable()) {
      break;
    }
    current = parent;
    chain.push_back(current);
  }

  const auto is_prompt_decay_particle = [&promptDecayPDGs](const edm4hep::MCParticle& particle) {
    return std::ranges::find(promptDecayPDGs, std::abs(particle.getPDG())) != promptDecayPDGs.end();
  };

  for (auto iterator = chain.rbegin(); iterator != chain.rend(); ++iterator) {
    if (!iterator->isAvailable()) {
      continue;
    }
    if (is_prompt_decay_particle(*iterator)) {
      continue;
    }
    return *iterator;
  }
  return original;
}

edm4hep::MutableMCParticle make(edm4hep::MCParticleCollection& coll, int pdg, int status) {
  auto p = coll.create();
  p.setPDG(pdg);
  p.setGeneratorStatus(status);
  return p;
}

} // namespace

TEST_CASE("truth::primaryFrom walks parent chains", "[LinkTruthUtils]") {
  const std::vector<int> promptDecayPDGs{111, 221, 331, 310, 3122};

  edm4hep::MCParticleCollection particles;
  edm4hep::CaloHitContributionCollection contribs;

  // (A) generator-status chain: pi+ (status 1) -> e- (0) -> gamma (0)
  auto a0 = make(particles, 211, 1);
  auto a1 = make(particles, 11, 0);
  auto a2 = make(particles, 22, 0);
  a1.addToParents(a0);
  a2.addToParents(a1);

  // (B) prompt-decay skip: pi0 (status 1) -> gamma (0) -> e- (0)
  auto b0 = make(particles, 111, 1);
  auto b1 = make(particles, 22, 0);
  auto b2 = make(particles, 11, 0);
  b1.addToParents(b0);
  b2.addToParents(b1);

  // (C) unavailable parent: e- (0, parent unavailable) -> gamma (0)
  auto c0 = make(particles, 11, 0);
  auto c1 = make(particles, 22, 0);
  c0.addToParents(edm4hep::MCParticle::makeEmpty());
  c1.addToParents(c0);

  // (C') unavailable parent, prompt-decay particle at the top: pi0 (0, parent
  // unavailable) -> gamma (0)
  auto d0 = make(particles, 111, 0);
  auto d1 = make(particles, 22, 0);
  d0.addToParents(edm4hep::MCParticle::makeEmpty());
  d1.addToParents(d0);

  // (D) all-prompt chain: K0S (status 1) -> pi0 (0), falls back to the original
  auto e0 = make(particles, 310, 1);
  auto e1 = make(particles, 111, 0);
  e1.addToParents(e0);

  // (E) negative PDG prompt decay: anti-Lambda (status 1) -> anti-proton (0)
  auto f0 = make(particles, -3122, 1);
  auto f1 = make(particles, -2212, 0);
  f1.addToParents(f0);

  // (F) orphan with status 0 and no parents
  auto g0 = make(particles, 13, 0);

  // (G) stop at non-zero generator status even though it has parents:
  // pi+ (1) -> mu+ (1) -> e+ (0)
  auto h0 = make(particles, 211, 1);
  auto h1 = make(particles, -13, 1);
  auto h2 = make(particles, -11, 0);
  h1.addToParents(h0);
  h2.addToParents(h1);

  // One contribution per particle (twice, to exercise cache hits), plus one
  // contribution without a particle
  for (int repeat = 0; repeat < 2; ++repeat) {
    for (const auto& p : particles) {
      auto c = contribs.create();
      c.setParticle(p);
    }
  }
  contribs.create();

  const auto id      = [](const edm4hep::MCParticle& p) { return p.getObjectID(); };
  const auto primary = [&](const edm4hep::MCParticle& p) {
    return id(eicrecon::truth::primaryFrom(p, promptDecayPDGs));
  };

  SECTION("expected primaries") {
    CHECK(primary(a0) == id(a0));
    CHECK(primary(a1) == id(a0));
    CHECK(primary(a2) == id(a0));

    CHECK(primary(b0) == id(b0)); // pi0 itself: all-prompt chain, original returned
    CHECK(primary(b1) == id(b1)); // gamma: pi0 skipped
    CHECK(primary(b2) == id(b1)); // e-: outermost non-prompt is the gamma

    CHECK(primary(c0) == id(c0));
    CHECK(primary(c1) == id(c0));

    CHECK(primary(d0) == id(d0));
    CHECK(primary(d1) == id(d1));

    CHECK(primary(e0) == id(e0));
    CHECK(primary(e1) == id(e1));

    CHECK(primary(f0) == id(f0));
    CHECK(primary(f1) == id(f1));

    CHECK(primary(g0) == id(g0));

    CHECK(primary(h1) == id(h1));
    CHECK(primary(h2) == id(h1));
  }

  SECTION("unavailable particle") {
    CHECK_FALSE(contribs[contribs.size() - 1].getParticle().isAvailable());
    CHECK_FALSE(
        eicrecon::truth::primaryFrom(contribs[contribs.size() - 1], promptDecayPDGs).isAvailable());
    eicrecon::truth::PrimaryParticleCache cache(promptDecayPDGs);
    CHECK_FALSE(cache.primaryFrom(contribs[contribs.size() - 1]).isAvailable());
    CHECK(cache.size() == 0);
  }

  SECTION("cached, uncached and legacy implementations agree") {
    eicrecon::truth::PrimaryParticleCache cache(promptDecayPDGs);
    for (const auto& contrib : contribs) {
      const auto legacy   = legacyPrimaryFrom(contrib, promptDecayPDGs);
      const auto uncached = eicrecon::truth::primaryFrom(contrib, promptDecayPDGs);
      const auto cached   = cache.primaryFrom(contrib);
      REQUIRE(legacy.isAvailable() == uncached.isAvailable());
      REQUIRE(legacy.isAvailable() == cached.isAvailable());
      if (legacy.isAvailable()) {
        CHECK(id(uncached) == id(legacy));
        CHECK(id(cached) == id(legacy));
      }
    }
    // one cache entry per distinct contributing particle
    CHECK(cache.size() == particles.size());
  }

  SECTION("empty prompt-decay list returns the outermost ancestor") {
    const std::vector<int> none;
    eicrecon::truth::PrimaryParticleCache cache(none);
    for (const auto& contrib : contribs) {
      const auto legacy = legacyPrimaryFrom(contrib, none);
      const auto cached = cache.primaryFrom(contrib);
      REQUIRE(legacy.isAvailable() == cached.isAvailable());
      if (legacy.isAvailable()) {
        CHECK(id(cached) == id(legacy));
      }
    }
    CHECK(id(cache.primaryFrom(b2)) == id(b0));
    CHECK(id(cache.primaryFrom(e1)) == id(e0));
  }
}
