// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#include "PandoraParticleIdPlugins.h"

#include <Helpers/XmlHelper.h>
#include <Objects/CaloHit.h>
#include <Objects/CartesianVector.h>
#include <Objects/Cluster.h>
#include <Objects/OrderedCaloHitList.h>
#include <Objects/ParticleFlowObject.h>
#include <Objects/Track.h>
#include <Pandora/PandoraEnumeratedTypes.h>
#include <Pandora/StatusCodes.h>
#include <Xml/tinyxml.h>
#include <list>
#include <string>
#include <utility>

namespace eicrecon {

bool PandoraEmShowerId::IsMatch(const pandora::Cluster* cluster) const {
  const float energy = cluster->GetElectromagneticEnergy();
  if (!(energy > 0)) {
    return false;
  }
  float hadronic = 0;
  for (const auto& [layer, hits] : cluster->GetOrderedCaloHitList()) {
    for (const pandora::CaloHit* hit : *hits) {
      if (hit->GetHitType() == pandora::HCAL) {
        hadronic += hit->GetElectromagneticEnergy();
      }
    }
  }
  return hadronic <= m_maxHadronicFraction * energy;
}

bool PandoraEmShowerId::IsMatch(const pandora::ParticleFlowObject* pfo) const {
  const auto& clusters = pfo->GetClusterList();
  return clusters.size() == 1 && this->IsMatch(clusters.front());
}

pandora::StatusCode PandoraEmShowerId::ReadSettings(const pandora::TiXmlHandle xmlHandle) {
  PANDORA_RETURN_RESULT_IF_AND_IF(
      pandora::STATUS_CODE_SUCCESS, pandora::STATUS_CODE_NOT_FOUND, !=,
      pandora::XmlHelper::ReadValue(xmlHandle, "MaxHadronicFraction", m_maxHadronicFraction));
  return pandora::STATUS_CODE_SUCCESS;
}

bool PandoraElectronId::IsMatch(const pandora::Cluster* cluster) const {
  const auto& tracks = cluster->GetAssociatedTrackList();
  if (tracks.size() != 1) {
    return false;
  }
  const float momentum = tracks.front()->GetMomentumAtDca().GetMagnitude();
  const float energy   = cluster->GetElectromagneticEnergy();
  return energy >= m_minEnergyOverMomentum * momentum &&
         energy <= m_maxEnergyOverMomentum * momentum && PandoraEmShowerId::IsMatch(cluster);
}

pandora::StatusCode PandoraElectronId::ReadSettings(const pandora::TiXmlHandle xmlHandle) {
  PANDORA_RETURN_RESULT_IF_AND_IF(
      pandora::STATUS_CODE_SUCCESS, pandora::STATUS_CODE_NOT_FOUND, !=,
      pandora::XmlHelper::ReadValue(xmlHandle, "MinEnergyOverMomentum", m_minEnergyOverMomentum));
  PANDORA_RETURN_RESULT_IF_AND_IF(
      pandora::STATUS_CODE_SUCCESS, pandora::STATUS_CODE_NOT_FOUND, !=,
      pandora::XmlHelper::ReadValue(xmlHandle, "MaxEnergyOverMomentum", m_maxEnergyOverMomentum));
  return PandoraEmShowerId::ReadSettings(xmlHandle);
}

} // namespace eicrecon
