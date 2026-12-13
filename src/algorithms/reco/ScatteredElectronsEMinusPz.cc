// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024 - 2026 Daniel Brandenburg, Dmitry Kalinkin, Stephen Maple

#include <Math/GenVector/LorentzVector.h>
#include <Math/GenVector/PxPyPzM4D.h>
#include <Math/Vector4Dfwd.h>
#include <edm4eic/Cluster.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4hep/Vector3f.h>
#include <edm4hep/utils/vector_utils.h>
#include <podio/ObjectID.h>
#include <podio/RelationRange.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "algorithms/reco/ScatteredElectronsEMinusPz.h"
#include "algorithms/reco/ScatteredElectronsEMinusPzConfig.h"

using ROOT::Math::PxPyPzEVector;
using ROOT::Math::PxPyPzMVector;

namespace eicrecon {

namespace {

  /**
   * @brief Fraction of energy in an eta-phi cone carried by the leading cluster of a particle
   *
   * @param rcp     - particle whose leading cluster defines the cone axis
   * @param rcparts - particles whose clusters are summed within the cone
   * @param cone_R  - eta-phi cone radius
   * @return leading cluster energy divided by the total cluster energy in the cone
   */
  double calc_isolation(const edm4eic::ReconstructedParticle& rcp,
                        const edm4eic::ReconstructedParticleCollection& rcparts, double cone_R) {

    std::optional<edm4eic::Cluster> lead_cluster;
    double max_energy = -1.0;

    for (const auto& cluster : rcp.getClusters()) {
      if (cluster.getEnergy() > max_energy) {
        max_energy   = cluster.getEnergy();
        lead_cluster = cluster;
      }
    }

    // If no clusters are associated with the reconstructed particle, return 0
    if (!lead_cluster.has_value()) {
      return 0.0;
    }

    const auto& lead_pos = lead_cluster->getPosition();
    double lead_eta      = edm4hep::utils::eta(lead_pos);
    double lead_phi      = edm4hep::utils::angleAzimuthal(lead_pos);

    const double cone_R2 = cone_R * cone_R;

    // Sum energy within cone centred on lead cluster
    double isolation_energy = 0.0;

    for (const auto& other_rcp : rcparts) {
      // Note: other_rcp will also iterate over the rcp passed to calc_isolation(), if
      // rcp is part of the rcparts collection
      for (const auto& other_cluster : other_rcp.getClusters()) {

        const auto& other_pos = other_cluster.getPosition();
        double other_eta      = edm4hep::utils::eta(other_pos);
        double other_phi      = edm4hep::utils::angleAzimuthal(other_pos);

        double d_eta = other_eta - lead_eta;
        double d_phi = std::remainder(other_phi - lead_phi, 2 * M_PI);

        // Check if the cluster is within the isolation cone
        if (d_eta * d_eta + d_phi * d_phi < cone_R2) {
          isolation_energy += other_cluster.getEnergy();
        }
      }
    }

    // Avoid division by zero
    if (isolation_energy <= 0) {
      return 0.0;
    }
    return lead_cluster->getEnergy() / isolation_energy;
  }

} // namespace

/**
   * @brief Initialize the ScatteredElectronsEMinusPz Algorithm
   */
void ScatteredElectronsEMinusPz::init() {}

/**
   * @brief Produce a list of scattered electron candidates
   *
   * @param rcparts - input collection of all reconstructed particles
   * @param rcele  - input collection of all electron candidates
   * @return std::unique_ptr<edm4eic::ReconstructedParticleCollection>
   */
void ScatteredElectronsEMinusPz::process(const ScatteredElectronsEMinusPz::Input& input,
                                         const ScatteredElectronsEMinusPz::Output& output) const {
  auto [rcparts, rcele] = input;
  auto [out_electrons]  = output;

  static const auto m_electron = m_particleSvc.particle(11).mass;
  static const auto m_pion     = m_particleSvc.particle(211).mass;

  // intermediate results (E-Pz, candidate), sorted before filling the output
  // collection; a vector (not a map keyed by E-Pz) so that candidates with
  // equal E-Pz are not silently dropped
  std::vector<std::pair<double, edm4eic::ReconstructedParticle>> scatteredElectrons;

  out_electrons->setSubsetCollection();

  trace("We have {} candidate electrons", rcele->size());

  // Lorentz Vector for the scattered electron,
  // hadronic final state, and individual hadron
  // We do it here to avoid creating objects inside the loops
  PxPyPzMVector vScatteredElectron;
  PxPyPzMVector vHadronicFinalState;
  PxPyPzMVector vHadron;

  for (const auto& e : *rcele) {
    // Do not cut on charge to account for charge-symmetric background

    // Cut on isolation
    double isolation = calc_isolation(e, *rcparts, m_cfg.isolationR);
    if (isolation < m_cfg.minIsolationEnergyFraction) {
      continue;
    }

    // reset the HadronicFinalState
    vHadronicFinalState.SetCoordinates(0, 0, 0, 0);

    // Set a vector for the electron we are considering now
    vScatteredElectron.SetCoordinates(e.getMomentum().x, e.getMomentum().y, e.getMomentum().z,
                                      m_electron);

    // Loop over reconstructed particles to
    // sum hadronic final state
    for (const auto& p : *rcparts) {
      // What we want is to add all reconstructed particles
      // except the one we are currently considering as the
      // (scattered) electron candidate.
      if (p.getObjectID() != e.getObjectID()) {
        vHadron.SetCoordinates(p.getMomentum().x, p.getMomentum().y, p.getMomentum().z,
                               m_pion // Assume pion for hadronic state
        );

        // Sum hadronic final state
        vHadronicFinalState += vHadron;
      } else {
        trace("Skipping electron in hadronic final state");
      }
    } // hadron loop (reconstructed particles)

    // Calculate the E-Pz for this electron
    // + hadron final state combination
    // For now we keep all electron
    // candidates but we will rank them by their E-Pz
    double EPz = (vScatteredElectron + vHadronicFinalState).E() -
                 (vScatteredElectron + vHadronicFinalState).Pz();
    trace("\tE-Pz={}", EPz);
    trace("\tScatteredElectron has Pxyz=( {}, {}, {} )", e.getMomentum().x, e.getMomentum().y,
          e.getMomentum().z);

    // Store the result of this calculation
    if (!std::isfinite(EPz)) {
      debug("Skipping electron candidate (index {}) with non-finite E-Pz = {}",
            e.getObjectID().index, EPz);
      continue;
    }
    scatteredElectrons.emplace_back(EPz, e);
  } // electron loop

  // descending in E-Pz; stable so that ties keep the input order
  std::ranges::stable_sort(scatteredElectrons, std::greater<>{},
                           [](const auto& kv) { return kv.first; });

  trace("Selecting candidates with {} < E-Pz < {}", m_cfg.minEMinusPz, m_cfg.maxEMinusPz);

  bool first = true;
  for (const auto& kv : scatteredElectrons) {

    double EMinusPz = kv.first;
    // Do not save electron candidates that
    // are not within range
    if (EMinusPz > m_cfg.maxEMinusPz || EMinusPz < m_cfg.minEMinusPz) {
      continue;
    }

    // For logging and development
    // report the highest E-Pz candidate chosen
    if (first) {
      trace("Max E-Pz Candidate:");
      trace("\tE-Pz={}", EMinusPz);
      trace("\tScatteredElectron has Pxyz=( {}, {}, {} )", kv.second.getMomentum().x,
            kv.second.getMomentum().y, kv.second.getMomentum().z);
      first = false;
    }
    out_electrons->push_back(kv.second);
  } // loop over candidates in descending E-Pz
}

} // namespace eicrecon
