// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#pragma once

#include <edm4hep/CaloHitContribution.h>
#include <edm4hep/MCParticle.h>
#include <gsl/pointers>
#include <podio/LinkNavigator.h>
#include <podio/ObjectID.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace eicrecon::truth {

template <typename LinkCollectionT> class EventLinkNavigator {
public:
  explicit EventLinkNavigator(const LinkCollectionT* links)
      : m_enabled(links != nullptr && !links->empty()) {
    if (m_enabled) {
      m_nav.emplace(*links);
    }
  }

  bool enabled() const { return m_enabled; }
  template <typename SrcT> auto linked(const SrcT& src) const {
    using ReturnT = decltype(std::declval<podio::LinkNavigator<LinkCollectionT>>().getLinked(src));
    return m_enabled ? m_nav->getLinked(src) : ReturnT{};
  }

private:
  bool m_enabled = false;
  std::optional<podio::LinkNavigator<LinkCollectionT>> m_nav;
};

template <typename RecT, typename SimT, typename LinkCollT, typename AssocCollT>
inline void addWeightedRelation(const RecT& rec, const SimT& sim, float weight,
                                gsl::not_null<LinkCollT*> links,
                                gsl::not_null<AssocCollT*> assocs) {
  auto link = links->create();
  link.setFrom(rec);
  link.setTo(sim);
  link.setWeight(weight);

  auto assoc = assocs->create();
  assoc.setRec(rec);
  assoc.setSim(sim);
  assoc.setWeight(weight);
}

// Walk back through parents to find the primary particle responsible for a hit
// contribution, skipping over particles whose PDG code is in `promptDecayPDGs`
// (e.g. pi0) so that their stable/longer-lived descendants are reported instead.
//
// The parent chain is followed (via the first parent) while the generator status
// is 0 and the parent is available. The outermost (i.e. furthest from `particle`)
// ancestor in that chain that is not a prompt-decay particle is returned. If every
// particle in the chain is a prompt-decay particle, `particle` itself is returned.
inline edm4hep::MCParticle primaryFrom(const edm4hep::MCParticle& particle,
                                       const std::vector<int>& promptDecayPDGs) {
  if (!particle.isAvailable()) {
    return particle;
  }

  const auto is_prompt_decay_particle = [&promptDecayPDGs](const edm4hep::MCParticle& p) {
    return std::ranges::find(promptDecayPDGs, std::abs(p.getPDG())) != promptDecayPDGs.end();
  };

  // Track the last non-prompt-decay particle seen while walking outwards; this is
  // equivalent to collecting the chain and searching it from the outermost end.
  edm4hep::MCParticle result  = particle; // fallback if the whole chain is prompt-decay
  edm4hep::MCParticle current = particle;
  while (true) {
    if (!is_prompt_decay_particle(current)) {
      result = current;
    }
    if (current.getGeneratorStatus() != 0 || current.parents_size() == 0) {
      break;
    }
    const auto parent = current.getParents(0);
    if (!parent.isAvailable()) {
      break;
    }
    current = parent;
  }
  return result;
}

inline edm4hep::MCParticle primaryFrom(const edm4hep::CaloHitContribution& contrib,
                                       const std::vector<int>& promptDecayPDGs) {
  return primaryFrom(contrib.getParticle(), promptDecayPDGs);
}

// Memoizing wrapper around primaryFrom(). Many hit contributions in a shower share
// the same MCParticle, so the parent walk is done once per distinct particle.
//
// Thread safety / reproducibility: instances must be local to a single process()
// call (i.e. per event); never store one as a (mutable) algorithm member. The cache
// is keyed on podio::ObjectID (collectionID, index), never on addresses, and is only
// used for lookups (never iterated), so it does not affect output ordering.
class PrimaryParticleCache {
public:
  explicit PrimaryParticleCache(const std::vector<int>& promptDecayPDGs)
      : m_promptDecayPDGs(promptDecayPDGs) {}

  edm4hep::MCParticle primaryFrom(const edm4hep::MCParticle& particle) {
    if (!particle.isAvailable()) {
      return particle;
    }
    const podio::ObjectID id = particle.getObjectID();
    // Objects not (yet) tracked in a collection do not have a unique ID: don't cache
    if (id.index < 0) {
      return truth::primaryFrom(particle, m_promptDecayPDGs);
    }
    if (const auto it = m_cache.find(id); it != m_cache.end()) {
      return it->second;
    }
    auto primary = truth::primaryFrom(particle, m_promptDecayPDGs);
    m_cache.emplace(id, primary);
    return primary;
  }

  edm4hep::MCParticle primaryFrom(const edm4hep::CaloHitContribution& contrib) {
    return primaryFrom(contrib.getParticle());
  }

  std::size_t size() const { return m_cache.size(); }

private:
  struct ObjectIDHash {
    std::size_t operator()(const podio::ObjectID& id) const noexcept {
      return std::hash<std::uint64_t>{}((static_cast<std::uint64_t>(id.collectionID) << 32) |
                                        static_cast<std::uint32_t>(id.index));
    }
  };

  const std::vector<int>& m_promptDecayPDGs;
  std::unordered_map<podio::ObjectID, edm4hep::MCParticle, ObjectIDHash> m_cache;
};

} // namespace eicrecon::truth
