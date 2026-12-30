// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2022 Wouter Deconinck, Barak Schmookler

#include <Math/GenVector/LorentzVector.h>
#include <Math/GenVector/PxPyPzE4D.h>
#include <Math/Vector4Dfwd.h>
#include <edm4eic/InclusiveKinematicsCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4hep/MCParticleCollection.h>
#include <edm4hep/Vector3f.h>
#include <cmath>
#include <tuple>

#include "Beam.h"
#include "Boost.h"
#include "InclusiveKinematicsESigma.h"

using ROOT::Math::PxPyPzEVector;

namespace eicrecon {

void InclusiveKinematicsESigma::init() {}

void InclusiveKinematicsESigma::process(const InclusiveKinematicsESigma::Input& input,
                                        const InclusiveKinematicsESigma::Output& output) const {

  const auto [mc_beam_electrons, mc_beam_hadrons, escat, hfs] = input;
  auto [out_kinematics]                                       = output;

  // Get first (should be only) beam electron
  if (mc_beam_electrons->empty()) {
    debug("No beam electron found");
    return;
  }
  const auto& ei_particle = (*mc_beam_electrons)[0];
  const PxPyPzEVector ei(round_beam_four_momentum(ei_particle.getMomentum(),
                                                  m_particleSvc.particle(ei_particle.getPDG()).mass,
                                                  electron_beam_pz_set, 0.0));

  // Get first (should be only) beam hadron
  if (mc_beam_hadrons->empty()) {
    debug("No beam hadron found");
    return;
  }
  const auto& pi_particle = (*mc_beam_hadrons)[0];
  const PxPyPzEVector pi(round_beam_four_momentum(pi_particle.getMomentum(),
                                                  m_particleSvc.particle(pi_particle.getPDG()).mass,
                                                  hadron_beam_pz_set, m_crossingAngle));

  // Get boost to colinear frame
  auto boost = determine_boost(ei, pi);

  // Get electron variables
  if (escat->empty()) {
    debug("No scattered electron found");
    return;
  }
  auto kf = escat->at(0);
  PxPyPzEVector e_lab(kf.getMomentum().x, kf.getMomentum().y, kf.getMomentum().z, kf.getEnergy());
  PxPyPzEVector e_boosted = apply_boost(boost, e_lab);
  auto pt_e               = e_boosted.Pt();
  auto sigma_e            = e_boosted.E() - e_boosted.Pz();

  // Get hadronic final state variables
  if (hfs->empty()) {
    debug("No hadronic final state found");
    return;
  }
  auto sigma_h = hfs->at(0).getSigma();

  if (sigma_h <= 0) {
    debug("No scattered electron found or sigma zero or negative");
    return;
  }

  auto sigma_tot = sigma_e + sigma_h;

  // Calculate kinematic variables
  const auto y_e = 1. - sigma_e / (2. * ei.energy());
  if (y_e >= 1) {
    // Unphysical y, would result in Q^2 < 0
    debug("Event with y_e = {} >= 1 skipped", y_e);
    return;
  }
  const auto Q2_e = (pt_e * pt_e) / (1. - y_e);

  const auto y_sig  = sigma_h / sigma_tot;
  const auto Q2_sig = (pt_e * pt_e) / (1. - y_sig);
  const auto x_sig  = Q2_sig / (4. * ei.energy() * pi.energy() * y_sig);
  if (x_sig <= 0 || x_sig >= 1) {
    // Unphysical x, would result in W^2 < M^2 (or W^2 < 0)
    debug("Event with x = {} outside (0,1) skipped", x_sig);
    return;
  }

  const auto Q2_esig = Q2_e;
  const auto x_esig  = x_sig;
  const auto y_esig  = Q2_esig / (4. * ei.energy() * pi.energy() *
                                  x_esig); //equivalent to (2*ei.energy() / sigma_tot)*y_sig
  if (y_esig >= 1) {
    // y > 0 is guaranteed by Q2_e > 0 and x_sig > 0, but y < 1 is not:
    // y_esig >= 1 when sigma_tot / (2 E_e) <= y_sig (large E - pz deficit)
    debug("Event with y = {} >= 1 skipped", y_esig);
    return;
  }
  const auto nu_esig = Q2_esig / (2. * pi.M() * x_esig);
  const auto W_esig  = sqrt(pi.M2() + 2 * pi.M() * nu_esig - Q2_esig);
  auto kin           = out_kinematics->create(x_esig, Q2_esig, W_esig, y_esig, nu_esig);
  kin.setScat(kf);

  // Debugging output
  debug("x,Q2,W,y,nu = {},{},{},{},{}", kin.getX(), kin.getQ2(), kin.getW(), kin.getY(),
        kin.getNu());
}

} // namespace eicrecon
