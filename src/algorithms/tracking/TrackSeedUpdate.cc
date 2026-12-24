// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#include "algorithms/tracking/TrackSeedUpdate.h"

#include <Evaluator/DD4hepUnits.h>
#include <edm4eic/Cov4f.h>
#include <edm4eic/Cov6f.h>
#include <edm4eic/Trajectory.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/MCParticle.h>
#include <edm4hep/Vector3f.h>
#include <edm4hep/Vector4f.h>
#include <podio/ObjectID.h>
#include <podio/RelationRange.h>
#include <podio/detail/LinkCollectionImpl.h>
#include <podio/detail/LinkCollectionIterator.h>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <map>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

#include "TrackSeedUpdateConfig.h"

namespace eicrecon {

namespace {

  // Speed of light from DD4hep, converted to EDM units (mm/ns)
  constexpr double c_light =
      dd4hep::c_light / (dd4hep::mm / dd4hep::ns) * (edm4eic::unit::mm / edm4eic::unit::ns);

  /// Strict ordering of ObjectIDs by (collectionID, index), independent of
  /// memory addresses (and of the podio version's own comparison operators)
  struct ObjectIDLess {
    bool operator()(const podio::ObjectID& a, const podio::ObjectID& b) const {
      return a.collectionID != b.collectionID ? a.collectionID < b.collectionID : a.index < b.index;
    }
  };

  /// chi2/ndf used for ranking; vertices without a valid ndf rank last
  double reducedChi2(const edm4eic::Vertex& vtx) {
    if (!(vtx.getNdf() > 0) || !std::isfinite(vtx.getChi2())) {
      return std::numeric_limits<double>::infinity();
    }
    return static_cast<double>(vtx.getChi2()) / static_cast<double>(vtx.getNdf());
  }

} // namespace

std::optional<std::size_t>
TrackSeedUpdate::selectEventT0Vertex(const edm4eic::VertexCollection& vertices) {
  std::optional<std::size_t> best;
  std::size_t bestNPart = 0;
  double bestChi2Ndf    = std::numeric_limits<double>::infinity();
  // Strict comparisons keep the lowest index on ties
  for (std::size_t i = 0; i < vertices.size(); ++i) {
    const auto vtx            = vertices[i];
    const std::size_t nPart   = vtx.getAssociatedParticles().size();
    const double chi2Ndf      = reducedChi2(vtx);
    const bool morePart       = nPart > bestNPart;
    const bool samePartBetter = nPart == bestNPart && chi2Ndf < bestChi2Ndf;
    if (!best.has_value() || morePart || samePartBetter) {
      best        = i;
      bestNPart   = nPart;
      bestChi2Ndf = chi2Ndf;
    }
  }
  return best;
}

void TrackSeedUpdate::init() {
  if (!(m_cfg.covarianceInflation > 0.F) || !std::isfinite(m_cfg.covarianceInflation)) {
    throw std::invalid_argument("TrackSeedUpdate: covarianceInflation must be positive");
  }
  if (!(m_cfg.timeErrorWithoutT0 > 0.F) || !std::isfinite(m_cfg.timeErrorWithoutT0)) {
    throw std::invalid_argument("TrackSeedUpdate: timeErrorWithoutT0 must be positive");
  }
}

void TrackSeedUpdate::process(const Input& input, const Output& output) const {
  const auto [tracks, vertices, particles, links] = input;
  auto [seeds, seed_params]                       = output;

  // Event t0, if given
  std::optional<edm4eic::Vertex> t0_vertex;
  if (m_cfg.useEventT0 && vertices != nullptr) {
    if (const auto idx = selectEventT0Vertex(*vertices); idx.has_value()) {
      t0_vertex = (*vertices)[*idx];
      debug("Event t0 = {} ns +- {} ns from vertex {} of {}",
            t0_vertex->getPosition().t / edm4eic::unit::ns,
            std::sqrt(t0_vertex->getPositionError().tt) / edm4eic::unit::ns, *idx,
            vertices->size());
    }
  }

  // Reconstructed PID, keyed by track ObjectID. The map is only used for
  // lookups; the first particle in collection order wins.
  std::map<podio::ObjectID, int, ObjectIDLess> reco_pdg;
  if (particles != nullptr) {
    for (const auto& particle : *particles) {
      if (particle.getPDG() == 0) {
        continue;
      }
      for (const auto& trk : particle.getTracks()) {
        reco_pdg.try_emplace(trk.getObjectID(), particle.getPDG());
      }
    }
  }

  // Truth PID, keyed by track ObjectID: the MCParticle with the largest
  // weight; the first link in collection order wins ties.
  std::map<podio::ObjectID, std::pair<float, int>, ObjectIDLess> truth_pdg;
  if (m_cfg.useTruthPID && links != nullptr) {
    for (const auto& link : *links) {
      const auto trk = link.getFrom();
      const auto mcp = link.getTo();
      if (!trk.isAvailable() || !mcp.isAvailable()) {
        continue;
      }
      const auto [it, inserted] =
          truth_pdg.try_emplace(trk.getObjectID(), link.getWeight(), mcp.getPDG());
      if (!inserted && link.getWeight() > it->second.first) {
        it->second = {link.getWeight(), mcp.getPDG()};
      }
    }
  }

  const double inflation = m_cfg.covarianceInflation;

  for (const auto& track : *tracks) {
    const auto trajectory = track.getTrajectory();
    if (!trajectory.isAvailable()) {
      debug("Track {} has no trajectory, no seed", track.getObjectID().index);
      continue;
    }

    // Perigee parameters: only the track head (type 0) is bound to the
    // perigee surface at the origin; other states would be misplaced
    std::optional<edm4eic::TrackParameters> perigee;
    for (const auto& pars : trajectory.getTrackParameters()) {
      if (pars.getType() == 0) {
        perigee = pars;
        break;
      }
    }
    if (!perigee.has_value()) {
      debug("Track {} has no perigee (type 0) track parameters, no seed",
            track.getObjectID().index);
      continue;
    }

    // PDG hypothesis
    const auto id = track.getObjectID();
    int pdg       = 0;
    if (const auto it_truth = truth_pdg.find(id); it_truth != truth_pdg.end()) {
      pdg = it_truth->second.second;
    } else if (const auto it_reco = reco_pdg.find(id); it_reco != reco_pdg.end()) {
      pdg = it_reco->second;
    }
    if (pdg == 0) {
      pdg = m_cfg.defaultPdg;
    }
    if (pdg == 0) {
      pdg = track.getPdg();
    }
    // Absolute value, as in Track::pdg and the Acts particle hypothesis;
    // the charge is in q/p
    pdg = std::abs(pdg);

    // Covariance [l0, l1, phi, theta, q/p, t]: inflate the spatial and
    // momentum block, keeping correlations
    edm4eic::Cov6f cov = perigee->getCovariance();
    for (unsigned i = 0; i < 5; ++i) {
      for (unsigned j = 0; j <= i; ++j) {
        cov(i, j) = static_cast<float>(cov(i, j) * inflation);
      }
    }

    double time = perigee->getTime();
    if (t0_vertex.has_value()) {
      // Event t0 replaces the time; it is independent of the track fit
      time = t0_vertex->getPosition().t;
      if (m_cfg.propagateT0ToPerigee) {
        const auto& vtx_pos = t0_vertex->getPosition();
        const auto& trk_pos = track.getPosition();
        const double theta  = perigee->getTheta();
        const double phi    = perigee->getPhi();
        // Signed path from the vertex to the perigee point along the track
        // direction; the two points are close, so the helix is a line here
        const double path =
            ((trk_pos.x - vtx_pos.x) * std::cos(phi) + (trk_pos.y - vtx_pos.y) * std::sin(phi)) *
                std::sin(theta) +
            (trk_pos.z - vtx_pos.z) * std::cos(theta);
        const double qOverP = perigee->getQOverP();
        double beta         = 1.;
        if (std::isfinite(qOverP) && qOverP != 0.) {
          const double p    = 1. / std::abs(qOverP) * edm4eic::unit::GeV;
          const double mass = m_particleSvc.particle(pdg).mass * edm4eic::unit::GeV;
          beta              = p / std::hypot(p, mass);
        }
        time += path / (beta * c_light);
      }
      for (unsigned i = 0; i < 5; ++i) {
        cov(5, i) = 0.F;
      }
      cov(5, 5) = t0_vertex->getPositionError().tt;
    } else if (m_cfg.keepTrackTimeVariance && pdg == std::abs(track.getPdg())) {
      for (unsigned i = 0; i < 6; ++i) {
        cov(5, i) = static_cast<float>(cov(5, i) * inflation);
      }
    } else {
      // Open time: the track time with a large, uncorrelated uncertainty
      for (unsigned i = 0; i < 5; ++i) {
        cov(5, i) = 0.F;
      }
      cov(5, 5) = m_cfg.timeErrorWithoutT0 * m_cfg.timeErrorWithoutT0;
    }

    auto pars = seed_params->create();
    pars.setType(-1); // seed
    pars.setSurface(perigee->getSurface());
    pars.setLoc(perigee->getLoc());
    pars.setPhi(perigee->getPhi());
    pars.setTheta(perigee->getTheta());
    pars.setQOverP(perigee->getQOverP());
    pars.setTime(static_cast<float>(time));
    pars.setPdg(pdg);
    pars.setCovariance(cov);

    auto seed = seeds->create();
    // The track parameters from ActsToTracks are bound to the perigee surface
    // at the origin, the target surface of CKFTracking
    seed.setPerigee({0.F, 0.F, 0.F});
    seed.setParams(pars);
    // Keep the original seed's hits and quality, where available
    if (const auto orig_seed = trajectory.getSeed(); orig_seed.isAvailable()) {
      seed.setQuality(orig_seed.getQuality());
      for (const auto& hit : orig_seed.getHits()) {
        seed.addToHits(hit);
      }
    }

    trace("Seed from track {}: pdg {}, t = {} ns +- {} ns, q/p = {} e/GeV",
          track.getObjectID().index, pdg, time / edm4eic::unit::ns,
          std::sqrt(cov(5, 5)) / edm4eic::unit::ns, perigee->getQOverP() * edm4eic::unit::GeV);
  }
}

} // namespace eicrecon
