// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Chun Yuen Tsang, Minho Kim

#include "CalorimeterCALOROCRecoLRMerger.h"

#include <DD4hep/Alignments.h>
#include <DD4hep/IDDescriptor.h>
#include <DD4hep/Objects.h>
#include <DD4hep/Readout.h>
#include <DD4hep/VolumeManager.h>
#include <Evaluator/DD4hepUnits.h>
#include <Math/GenVector/Cartesian3D.h>
#include <Math/GenVector/DisplacementVector3D.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/SimCalorimeterHit.h>
#include <edm4hep/Vector3f.h>
#include <podio/LinkNavigator.h>
#include <podio/detail/Link.h>
#include <podio/detail/LinkCollectionImpl.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include "algorithms/calorimetry/CalorimeterCALOROCRecoLRMergerConfig.h"

namespace eicrecon {

double CalorimeterCALOROCRecoLRMerger::_energyCor(double referencePos, double energy,
                                                  double z) const {
  double length = std::abs(referencePos - z);
  double factor =
      m_cfg.attenuationParameters[0] * std::exp(-length / m_cfg.attenuationParameters[1]) +
      (1 - m_cfg.attenuationParameters[0]) * std::exp(-length / m_cfg.attenuationParameters[2]);
  return energy / factor;
}

void CalorimeterCALOROCRecoLRMerger::init() {

  if (m_cfg.attenuationReferencePositionNamePos.empty() ||
      m_cfg.attenuationReferencePositionNameNeg.empty()) {
    throw std::runtime_error("Both attenuation reference position names must be configured");
  }
  if (m_cfg.readout.empty()) {
    throw std::runtime_error("A readout name is required to decode cell IDs");
  }
  if (m_cfg.attenuationParameters.size() != 3) {
    throw std::runtime_error("attenuationParameters requires three coefficients");
  }
  if (!m_cfg.useNpeHitPos && m_cfg.lightSpeedParameters.size() != 2) {
    throw std::runtime_error("lightSpeedParameters requires an offset and a slope");
  }

  m_reference_z_p = m_detector->constant<double>(m_cfg.attenuationReferencePositionNamePos) *
                    edm4eic::unit::mm / dd4hep::mm;
  m_reference_z_n = m_detector->constant<double>(m_cfg.attenuationReferencePositionNameNeg) *
                    edm4eic::unit::mm / dd4hep::mm;

  // local detector name has higher priority
  if (!m_cfg.localDetElement.empty()) {
    try {
      m_local = m_detector->detector(m_cfg.localDetElement);
    } catch (...) {
      throw std::runtime_error("Failed to load local coordinate system from DetElement " +
                               m_cfg.localDetElement);
    }
  } else {
    auto id_spec = m_detector->readout(m_cfg.readout).idSpec();
    std::vector<std::pair<std::string, int>> fields;
    for (const auto& f : m_cfg.localDetFields) {
      fields.emplace_back(f, 0);
    }
    local_mask = id_spec.get_mask(fields);
    // use all fields if nothing provided
    if (fields.empty()) {
      local_mask = ~static_cast<decltype(local_mask)>(0);
    }
  }
}

void CalorimeterCALOROCRecoLRMerger::process(
    const CalorimeterCALOROCRecoLRMerger::Input& input,
    const CalorimeterCALOROCRecoLRMerger::Output& output) const {

  const auto [recHitsP, recHitsN, linksP, linksN]     = input;
  auto [recohits, rawhits, rawhitsLink, rawhitsAssoc] = output;

  // match the hits from the two sides by cellID
  std::unordered_map<uint64_t, size_t> cellID2RecHitNID;
  for (size_t i = 0; i < recHitsN->size(); ++i) {
    cellID2RecHitNID[recHitsN->at(i).getCellID()] = i;
  }

  // truth links of the single-sided raw hits
  const podio::LinkNavigator linkNavP(*linksP);
  const podio::LinkNavigator linkNavN(*linksN);

  for (const auto& recHitP : *recHitsP) {
    const auto cellID = recHitP.getCellID();

    // ignore data point if the hit is not showing up on both sides
    auto it = cellID2RecHitNID.find(cellID);
    if (it == cellID2RecHitNID.end()) {
      continue;
    }
    const auto& recHitN = recHitsN->at(it->second);

    // sim hits behind the two single-sided raw hits
    const auto simHitsP = linkNavP.getLinked(recHitP.getRawHit());
    const auto simHitsN = linkNavN.getLinked(recHitN.getRawHit());

    const double tP = recHitP.getTime();
    const double tN = recHitN.getTime();

    // get position of the hit
    double zpos = 0;
    if (m_cfg.useNpeHitPos) {
      if (simHitsP.empty()) {
        continue;
      }
      for (const auto& [simHit, weight] : simHitsP) {
        zpos += weight * simHit.getPosition().z;
      }
    } else {
      zpos = m_cfg.lightSpeedParameters[0] + (tN - tP) * m_cfg.lightSpeedParameters[1];
    }

    // Bound z by the readout end positions.
    zpos = std::max(m_reference_z_n, std::min(m_reference_z_p, zpos));

    const double time = 0.5 * (tP + tN);

    // attenuation correction, then geometric mean of the two ends
    const double corEP = _energyCor(m_reference_z_p, recHitP.getEnergy(), zpos);
    const double corEN = _energyCor(m_reference_z_n, recHitN.getEnergy(), zpos);
    const double corE  = std::sqrt(corEP * corEN);

    // x and y come from the single-sided hit, z from the estimate above
    const auto& posP = recHitP.getPosition();
    dd4hep::Position gpos(posP.x * dd4hep::mm, posP.y * dd4hep::mm, zpos * dd4hep::mm);

    dd4hep::DetElement local = m_local;
    if (m_cfg.localDetElement.empty()) {
      auto volman = m_detector->volumeManager();
      if (!volman.isValid()) {
        throw std::runtime_error("CALOROC merger requires a valid volume manager");
      }
      try {
        local = volman.lookupDetElement(cellID & local_mask);
      } catch (const std::runtime_error& e) {
        warning("Skipping CALOROC hit with cellID={:#x}: {}", cellID, e.what());
        continue;
      }
    }
    const auto lpos = local.nominal().worldToLocal(gpos);

    // raw hit: keep the P-side amplitude, and the combined time
    edm4hep::MutableRawCalorimeterHit rawhit;
    rawhit.setCellID(cellID);
    rawhit.setAmplitude(recHitP.getRawHit().getAmplitude());
    rawhit.setTimeStamp(static_cast<std::int32_t>(std::llround(time / edm4eic::unit::ns)));

    // link the combined raw hit to all sim hits behind either end, weighted by their energy
    double edep = 0;
    for (const auto* simHits : {&simHitsP, &simHitsN}) {
      for (const auto& [simHit, weight] : *simHits) {
        edep += simHit.getEnergy();
      }
    }
    if (edep > 0.0) {
      for (const auto* simHits : {&simHitsP, &simHitsN}) {
        for (const auto& [simHit, weight] : *simHits) {
          const auto fraction = static_cast<float>(simHit.getEnergy() / edep);

          auto link = rawhitsLink->create();
          link.setFrom(rawhit);
          link.setTo(simHit);
          link.setWeight(fraction);

          auto assoc = rawhitsAssoc->create();
          assoc.setRawHit(rawhit);
          assoc.setSimHit(simHit);
          assoc.setWeight(fraction);
        }
      }
    }

    const decltype(edm4eic::CalorimeterHitData::position) position(
        gpos.x() / dd4hep::mm, gpos.y() / dd4hep::mm, gpos.z() / dd4hep::mm);
    const decltype(edm4eic::CalorimeterHitData::local) local_position(
        lpos.x() / dd4hep::mm, lpos.y() / dd4hep::mm, lpos.z() / dd4hep::mm);

    auto recohit = recohits->create(cellID, corE, 0, time, 0, position, recHitP.getDimension(),
                                    recHitP.getSector(), recHitP.getLayer(), local_position);
    recohit.setRawHit(rawhit);
    rawhits->push_back(rawhit);
  }
}

} // namespace eicrecon
