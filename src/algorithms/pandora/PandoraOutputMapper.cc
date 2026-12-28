// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#include "PandoraOutputMapper.h"

#include <Api/PandoraApi.h>
#include <Objects/CartesianVector.h>
#include <Objects/ParticleFlowObject.h>
#include <Objects/Track.h>
#include <Pandora/PandoraInternal.h>
#include <Pandora/StatusCodes.h>
#include <edm4eic/Track.h>
#include <edm4hep/Vector3f.h>
#include <cstdint>

namespace eicrecon {

void PandoraOutputMapper::retrievePFOs(const pandora::Pandora& pandora,
                                       edm4eic::ReconstructedParticleCollection& outputParticles) {

  const pandora::PfoList* pPfoList = nullptr;
  if (PandoraApi::GetCurrentPfoList(pandora, pPfoList) != pandora::STATUS_CODE_SUCCESS ||
      pPfoList == nullptr) {
    return;
  }

  for (const pandora::ParticleFlowObject* pfo : *pPfoList) {
    auto particle = outputParticles.create();

    // PDG code and charge
    particle.setPDG(pfo->GetParticleId());
    particle.setCharge(static_cast<float>(pfo->GetCharge()));

    // Energy, momentum and mass
    const pandora::CartesianVector& mom = pfo->GetMomentum();
    particle.setEnergy(pfo->GetEnergy());
    particle.setMomentum(edm4hep::Vector3f(mom.GetX(), mom.GetY(), mom.GetZ()));
    particle.setMass(pfo->GetMass());

    // Number of associated clusters, until the clusters themselves are written out
    particle.setType(static_cast<std::int32_t>(pfo->GetClusterList().size()));

    // The parent address is that of the track in PandoraInputMapper
    for (const pandora::Track* track : pfo->GetTrackList()) {
      particle.addToTracks(*static_cast<const edm4eic::Track*>(track->GetParentAddress()));
    }
  }
}

} // namespace eicrecon
