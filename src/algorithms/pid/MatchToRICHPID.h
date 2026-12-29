// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2022, 2023, Sylvester Joosten, Wouter Deconinck, Dmitry Romanov, Christopher Dilks

#pragma once

#include <algorithms/algorithm.h>
#include <edm4eic/CherenkovParticleIDCollection.h>
#include <edm4eic/MCRecoParticleAssociationCollection.h>
#include <edm4eic/MCRecoParticleLinkCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4hep/ParticleIDCollection.h>
#include <optional>
#include <string>
#include <string_view>

#include "MatchToRICHPIDConfig.h"
#include "algorithms/interfaces/WithPodConfig.h"
#include "services/particle/ParticleSvc.h"

namespace eicrecon {

using MatchToRICHPIDAlgorithm = algorithms::Algorithm<
    algorithms::Input<edm4eic::ReconstructedParticleCollection,
                      std::optional<edm4eic::MCRecoParticleLinkCollection>,
                      edm4eic::CherenkovParticleIDCollection>,
    algorithms::Output<
        edm4eic::ReconstructedParticleCollection, edm4eic::MCRecoParticleLinkCollection,
        edm4eic::MCRecoParticleAssociationCollection, edm4hep::ParticleIDCollection>>;

class MatchToRICHPID : public MatchToRICHPIDAlgorithm, public WithPodConfig<MatchToRICHPIDConfig> {
public:
  MatchToRICHPID(std::string_view name)
      : MatchToRICHPIDAlgorithm{name,
                                {"inputReconstructedParticlesCollection", "inputLinksCollection",
                                 "inputCherenkovParticleIDCollection"},
                                {"outputReconstructedParticlesCollection", "outputLinks",
                                 "outputAssociationsCollection"},
                                "Matches tracks to Cherenkov PIDs"} {};

  void init() final;
  void process(const Input&, const Output&) const final;

private:
  bool linkCherenkovPID(edm4eic::MutableReconstructedParticle& in_part,
                        const edm4eic::CherenkovParticleIDCollection& in_pids,
                        edm4hep::ParticleIDCollection& out_pids) const;

  const algorithms::ParticleSvc& m_particleSvc = algorithms::ParticleSvc::instance();
};

} // namespace eicrecon
