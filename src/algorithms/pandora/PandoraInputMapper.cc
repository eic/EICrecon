// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#include "PandoraInputMapper.h"

#include <Api/PandoraApi.h>
#include <Objects/CartesianVector.h>
#include <Objects/TrackState.h>
#include <Pandora/StatusCodes.h>
#include <edm4eic/TrackPoint.h>
#include <edm4hep/Vector3f.h>
#include <podio/RelationRange.h>
#include <cmath>
#include <optional>
#include <vector>

#include "algorithms/pandora/PandoraCalorimeterLayers.h"
#include "algorithms/pandora/PandoraPFAConfig.h"
#include "services/particle/ParticleSvc.h"

namespace eicrecon {

void PandoraInputMapper::addCaloHits(const edm4eic::CalorimeterHitCollection& hits,
                                     pandora::HitType hitType, pandora::HitRegion hitRegion,
                                     const PandoraCaloHitConfig& config) {
  for (const auto& hit : hits) {
    const auto& pos = hit.getPosition(); // mm

    PandoraApi::CaloHit::Parameters params;
    params.m_positionVector = pandora::CartesianVector(pos.x, pos.y, pos.z);
    // Expected direction: unit vector pointing outward from IP
    const float rxy = std::hypot(pos.x, pos.y);
    const float r   = std::hypot(rxy, pos.z);
    if (r > 0) {
      params.m_expectedDirection = pandora::CartesianVector(pos.x / r, pos.y / r, pos.z / r);
    } else {
      params.m_expectedDirection = pandora::CartesianVector(0, 0, 1);
    }
    // Cell normal: radial unit vector in transverse plane (barrel) or along z (endcap)
    if (hitRegion == pandora::BARREL && rxy > 0) {
      params.m_cellNormalVector = pandora::CartesianVector(pos.x / rxy, pos.y / rxy, 0);
    } else {
      params.m_cellNormalVector = pandora::CartesianVector(0, 0, pos.z > 0 ? 1 : -1);
    }

    // Cell geometry: use rectangular approximation
    params.m_cellGeometry  = pandora::RECTANGULAR;
    const auto& dim        = hit.getDimension(); // mm
    const bool useHitSize  = !(config.cellSize > 0);
    params.m_cellSize0     = useHitSize ? std::abs(dim.x) : static_cast<float>(config.cellSize);
    params.m_cellSize1     = useHitSize ? std::abs(dim.y) : static_cast<float>(config.cellSize);
    params.m_cellThickness = std::abs(dim.z);

    // Material budget: not available per hit. This is used by the LCContent shower profile and
    // particle ID plugins, which are not registered.
    params.m_nCellRadiationLengths   = 0;
    params.m_nCellInteractionLengths = 0;

    // Reconstructed hits are calibrated at one scale, whether they are electromagnetic or hadronic
    const auto energy              = static_cast<float>(hit.getEnergy() * config.energyScale);
    params.m_time                  = hit.getTime();   // ns
    params.m_inputEnergy           = hit.getEnergy(); // GeV
    params.m_mipEquivalentEnergy   = static_cast<float>(hit.getEnergy() / config.mipEnergy);
    params.m_electromagneticEnergy = energy; // GeV
    params.m_hadronicEnergy        = energy; // GeV

    params.m_isDigital = false;
    params.m_hitType   = hitType;
    params.m_hitRegion = hitRegion;
    // Calorimeters without layers have hits with layer -1
    params.m_layer = static_cast<unsigned int>(hit.getLayer() < 0 ? 0 : hit.getLayer());
    params.m_isInOuterSamplingLayer = false;
    params.m_pParentAddress         = static_cast<const void*>(&m_hits.emplace_back(hit));

    PANDORA_THROW_RESULT_IF(pandora::STATUS_CODE_SUCCESS, !=,
                            PandoraApi::CaloHit::Create(*m_pandora, params));
  }
}

void PandoraInputMapper::addTracks(const edm4eic::TrackSegmentCollection& segments,
                                   const PandoraCalorimeterLayers& layers) {
  auto& particleSvc = algorithms::ParticleSvc::instance();

  for (const auto& segment : segments) {
    const auto track = segment.getTrack();
    if (!track.isAvailable()) {
      continue;
    }
    const int charge = static_cast<int>(std::lround(track.getCharge()));
    if (charge == 0) {
      continue;
    }

    // Projection to the first calorimeter
    std::optional<edm4eic::TrackPoint> caloPoint;
    bool isEndcap = false;
    for (const auto& point : segment.getPoints()) {
      const auto* calorimeter = layers.find(point);
      if (calorimeter != nullptr && (!caloPoint || point.pathlength < caloPoint->pathlength)) {
        caloPoint = point;
        isEndcap  = calorimeter->region != PandoraCaloRegion::BARREL;
      }
    }

    // Perigee position and momentum
    const auto& mom = track.getMomentum(); // GeV
    const auto& pos = track.getPosition(); // mm

    PandoraApi::Track::Parameters params;
    // d0 and z0: transverse and longitudinal impact parameters at perigee
    params.m_d0 = std::hypot(pos.x, pos.y); // mm
    params.m_z0 = pos.z;                    // mm

    // Use the pion hypothesis for tracks without particle ID
    const int pdg       = track.getPdg() != 0 ? track.getPdg() : charge * 211;
    params.m_particleId = pdg;
    params.m_charge     = charge;
    params.m_mass       = static_cast<float>(particleSvc.particle(pdg).mass); // GeV

    const pandora::TrackState startState(pos.x, pos.y, pos.z, mom.x, mom.y, mom.z);
    pandora::TrackState caloState = startState;
    if (caloPoint) {
      const auto& x = caloPoint->position; // mm
      const auto& p = caloPoint->momentum; // GeV
      caloState     = pandora::TrackState(x.x, x.y, x.z, p.x, p.y, p.z);
    }
    params.m_momentumAtDca           = startState.GetMomentum();
    params.m_trackStateAtStart       = startState;
    params.m_trackStateAtEnd         = caloState;
    params.m_trackStateAtCalorimeter = caloState;
    params.m_timeAtCalorimeter       = caloPoint ? caloPoint->time : track.getTime(); // ns

    params.m_reachesCalorimeter    = caloPoint.has_value();
    params.m_isProjectedToEndCap   = isEndcap;
    params.m_canFormPfo            = caloPoint.has_value();
    params.m_canFormClusterlessPfo = true;
    params.m_pParentAddress        = static_cast<const void*>(&m_tracks.emplace_back(track));

    PANDORA_THROW_RESULT_IF(pandora::STATUS_CODE_SUCCESS, !=,
                            PandoraApi::Track::Create(*m_pandora, params));
  }
}

} // namespace eicrecon
