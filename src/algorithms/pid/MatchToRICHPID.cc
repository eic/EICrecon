// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2022 - 2024, Sylvester Joosten, Wouter Deconinck, Dmitry Romanov, Christopher Dilks, Dmitry Kalinkin

#include "MatchToRICHPID.h"

#include <edm4eic/TrackPoint.h>
#include <edm4eic/TrackSegmentCollection.h>
#include <edm4hep/MCParticle.h>
#include <edm4hep/Vector3f.h>
#include <edm4hep/utils/vector_utils.h>
#include <podio/LinkNavigator.h>
#include <podio/ObjectID.h>
#include <podio/RelationRange.h>
#include <podio/detail/Link.h>
#include <podio/detail/LinkCollectionImpl.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <numbers>
#include <tuple>
#include <utility>
#include <vector>

#include "algorithms/interfaces/LinkTruthUtils.h"
#include "algorithms/pid/ConvertParticleID.h"
#include "algorithms/pid/MatchToRICHPIDConfig.h"

namespace eicrecon {

void MatchToRICHPID::init() {}

void MatchToRICHPID::process(const MatchToRICHPID::Input& input,
                             const MatchToRICHPID::Output& output) const {
  const auto [parts_in, links_in, drich_cherenkov_pid] = input;
  auto [parts_out, links_out, assocs_out, pids]        = output;
  const truth::EventLinkNavigator<edm4eic::MCRecoParticleLinkCollection> link_nav(links_in);

  for (auto part_in : *parts_in) {
    auto part_out = part_in.clone();

    // link Cherenkov PID objects
    auto success = linkCherenkovPID(part_out, *drich_cherenkov_pid, *pids);
    if (success) {
      trace("Previous PDG vs. CherenkovPID PDG: {:>10} vs. {:<10}", part_in.getPDG(),
            part_out.getParticleIDUsed().isAvailable() ? part_out.getParticleIDUsed().getPDG() : 0);
    }

    for (const auto& [sim_particle, weight] : link_nav.linked(part_in)) {
      auto link_out = links_out->create();
      link_out.setFrom(part_out);
      link_out.setTo(sim_particle);
      link_out.setWeight(weight);
      auto assoc_out = assocs_out->create();
      assoc_out.setRec(part_out);
      assoc_out.setSim(sim_particle);
      assoc_out.setWeight(weight);
    }

    parts_out->push_back(part_out);
  }
}

/* link PID objects to input particle
     * - finds `CherenkovParticleID` object in `in_pids` associated to particle `in_part`
     *   by proximity matching to the associated track
     * - converts this `CherenkovParticleID` object's PID hypotheses to `ParticleID` objects,
     *   relates them to `in_part`, and adds them to the collection `out_pids` for persistency
     * - sets the PID decision (`particleIDUsed`, `PDG`, `mass`, `energy`) from the hypothesis
     *   with the highest likelihood, if that likelihood is positive
     * - returns `true` iff PID objects were found and linked, and a PID decision was made
     */
bool MatchToRICHPID::linkCherenkovPID(edm4eic::MutableReconstructedParticle& in_part,
                                      const edm4eic::CherenkovParticleIDCollection& in_pids,
                                      edm4hep::ParticleIDCollection& out_pids) const {

  // skip this particle, if neutral
  if (std::abs(in_part.getCharge()) < 0.001) {
    return false;
  }

  // structure to store list of candidate matches
  struct ProxMatch {
    double match_dist;
    std::size_t pid_idx;
  };
  std::vector<ProxMatch> prox_match_list;

  // get input reconstructed particle momentum angles
  auto in_part_p   = in_part.getMomentum();
  auto in_part_eta = edm4hep::utils::eta(in_part_p);
  auto in_part_phi = edm4hep::utils::angleAzimuthal(in_part_p);
  trace("Input particle: (eta,phi) = ( {:>5.4}, {:>5.4} deg )", in_part_eta,
        in_part_phi * 180.0 / M_PI);

  // loop over input CherenkovParticleID objects
  for (std::size_t in_pid_idx = 0; in_pid_idx < in_pids.size(); in_pid_idx++) {
    auto in_pid = in_pids.at(in_pid_idx);

    // get charged particle track associated to this CherenkovParticleID object
    auto in_track = in_pid.getChargedParticle();
    if (!in_track.isAvailable()) {
      error("found CherenkovParticleID object with no chargedParticle");
      return false;
    }
    if (in_track.points_size() == 0) {
      error("found chargedParticle for CherenkovParticleID, but it has no TrackPoints");
      return false;
    }

    // get average momentum direction of the track's TrackPoints
    decltype(edm4eic::TrackPoint::momentum) in_track_p{0.0, 0.0, 0.0};
    for (const auto& in_track_point : in_track.getPoints()) {
      in_track_p = in_track_p + (in_track_point.momentum / in_track.points_size());
    }
    auto in_track_eta = edm4hep::utils::eta(in_track_p);
    auto in_track_phi = edm4hep::utils::angleAzimuthal(in_track_p);

    // calculate dist(eta,phi), with the azimuthal difference wrapped into [-pi, pi]
    auto delta_phi  = std::remainder(in_part_phi - in_track_phi, 2 * std::numbers::pi);
    auto match_dist = std::hypot(in_part_eta - in_track_eta, delta_phi);

    // check if the match is close enough: within user-specified tolerances
    auto match_is_close = std::abs(in_part_eta - in_track_eta) < m_cfg.etaTolerance &&
                          std::abs(delta_phi) < m_cfg.phiTolerance;
    if (match_is_close) {
      prox_match_list.push_back(ProxMatch{.match_dist = match_dist, .pid_idx = in_pid_idx});
    }

    // logging
    trace("  - (eta,phi) = ( {:>5.4}, {:>5.4} deg ),  match_dist = {:<5.4}{}", in_track_eta,
          in_track_phi * 180.0 / M_PI, match_dist, match_is_close ? " => CLOSE!" : "");

  } // end loop over input CherenkovParticleID objects

  // check if at least one match was found
  if (prox_match_list.empty()) {
    trace("  => no matching CherenkovParticleID found for this particle");
    return false;
  }

  // choose the closest matching CherenkovParticleID object corresponding to this input reconstructed particle
  auto closest_prox_match = *std::ranges::min_element(
      prox_match_list, [](ProxMatch a, ProxMatch b) { return a.match_dist < b.match_dist; });
  auto in_pid_matched = in_pids.at(closest_prox_match.pid_idx);
  trace("  => best match: match_dist = {:<5.4} at idx = {}", closest_prox_match.match_dist,
        closest_prox_match.pid_idx);

  // convert `CherenkovParticleID` object's hypotheses => set of `ParticleID` objects
  auto out_pid_index_map = ConvertParticleID::ConvertToParticleIDs(in_pid_matched, out_pids, true);
  if (out_pid_index_map.empty()) {
    error("found CherenkovParticleID object with no hypotheses");
    return false;
  }

  // relate matched ParticleID objects to output particle
  for (const auto& [out_pids_index, out_pids_id] : out_pid_index_map) {
    const auto& out_pid = out_pids.at(out_pids_index);
    if (out_pid.getObjectID().index != static_cast<int>(out_pids_id)) { // sanity check
      error("indexing error in `edm4eic::ParticleID` collection");
      return false;
    }
    in_part.addToParticleIDs(out_pid);
  }

  // choose the PID decision: the hypothesis with the highest likelihood, which is the first
  // one after sorting (a stable sort, so ties keep the order of the IRT hypotheses).
  // IRT hypothesis weights are sums of non-negative PDF integrals over detected photons,
  // which start at 0, so a best weight that is not positive means that no photon was
  // compatible with any hypothesis: there is no PID information, and no decision is made.
  const auto best_pid = in_part.getParticleIDs().at(0);
  if (!(best_pid.getLikelihood() > 0)) {
    trace("  => best hypothesis has likelihood {}; no PID decision", best_pid.getLikelihood());
    return false;
  }

  // IRT hypotheses carry unsigned PDG codes (e.g. 11, 211, 321, 2212 from `pdgList`):
  // sign the code so that the particle's charge matches the reconstructed charge
  // (e.g. pi- => -211, but e- => +11)
  // Note that future changes may introduce signed PDG hypotheses
  const int hyp_pdg        = std::abs(best_pid.getPDG());
  const auto& hyp_particle = m_particleSvc.particle(hyp_pdg);
  if (hyp_particle.pdgCode != hyp_pdg || hyp_particle.charge == 0) {
    warning("best hypothesis PDG {} is not a known charged particle; no PID decision", hyp_pdg);
    return false;
  }
  const int signed_pdg =
      (hyp_particle.charge > 0) == (in_part.getCharge() > 0) ? hyp_pdg : -hyp_pdg;

  in_part.setParticleIDUsed(best_pid);
  in_part.setGoodnessOfPID(1); // FIXME: not used yet, aside from 0=noPID vs 1=hasPID
  in_part.setPDG(signed_pdg);
  in_part.setMass(hyp_particle.mass);
  in_part.setEnergy(
      std::hypot(edm4hep::utils::magnitude(in_part.getMomentum()), hyp_particle.mass));

  // trace logging
  trace("    {:.^50}", " PID results ");
  trace("      Hypotheses (sorted):");
  for (auto hyp : in_part.getParticleIDs()) {
    float npe =
        hyp.parameters_size() > 0 ? hyp.getParameters(0) : -1; // assume NPE is the first parameter
    trace("{:{}}{:>6}  {:>10.8}  {:>10.8}", "", 8, hyp.getPDG(), hyp.getLikelihood(), npe);
  }
  trace("    {:'^50}", "");

  return true;
}
} // namespace eicrecon
