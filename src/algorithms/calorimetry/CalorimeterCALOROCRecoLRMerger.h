// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Chun Yuen Tsang, Minho Kim

#pragma once

#include <DD4hep/DetElement.h>
#include <DD4hep/Detector.h>
#include <algorithms/algorithm.h>
#include <algorithms/geo.h>
#include <edm4eic/CalorimeterHitCollection.h>
#include <edm4eic/MCRecoCalorimeterHitAssociationCollection.h>
#include <edm4eic/MCRecoCalorimeterHitLinkCollection.h>
#include <edm4hep/RawCalorimeterHitCollection.h>
#include <cstddef>
#include <gsl/pointers>
#include <optional>
#include <string>
#include <string_view>

#include "CalorimeterCALOROCRecoLRMergerConfig.h"
#include "algorithms/interfaces/WithPodConfig.h"

namespace eicrecon {

// Combines the calibrated single-sided hits from two CalorimeterCALOROCReco (P and N side):
//  - estimates z from the difference of the times of arrival at both ends
//  - corrects both energies for attenuation along the fiber
//  - estimates the energy as sqrt(E_P * E_N)
//  - links the combined raw hit to all sim hits that the two single-sided raw hits are linked to
// The links are optional. They are only used for the MC truth and, if configured, the truth z.
using CalorimeterCALOROCRecoLRMergerAlgorithm = algorithms::Algorithm<
    algorithms::Input<edm4eic::CalorimeterHitCollection, edm4eic::CalorimeterHitCollection,
                      std::optional<edm4eic::MCRecoCalorimeterHitLinkCollection>,
                      std::optional<edm4eic::MCRecoCalorimeterHitLinkCollection>>,
    algorithms::Output<edm4eic::CalorimeterHitCollection, edm4hep::RawCalorimeterHitCollection,
                       edm4eic::MCRecoCalorimeterHitLinkCollection,
                       edm4eic::MCRecoCalorimeterHitAssociationCollection>>;

class CalorimeterCALOROCRecoLRMerger : public CalorimeterCALOROCRecoLRMergerAlgorithm,
                                       public WithPodConfig<CalorimeterCALOROCRecoLRMergerConfig> {

public:
  CalorimeterCALOROCRecoLRMerger(std::string_view name)
      : CalorimeterCALOROCRecoLRMergerAlgorithm{
            name,
            {"inputRecHitPCollection", "inputRecHitNCollection", "inputRawLinkP", "inputRawLinkN"},
            {"outputRecHitCollection", "outputRawHitCollection", "outputRawLink", "outputRawAssoc"},
            "Combine the P and N sided CALOROC hits into one hit, with z and attenuation."} {}

  void init() final;
  void process(const Input&, const Output&) const final;

private:
  double m_reference_z_p{0}, m_reference_z_n{0};

  dd4hep::DetElement m_local;
  std::size_t local_mask = ~static_cast<std::size_t>(0);

  double _energyCor(double referencePos, double energy, double z) const;

  const dd4hep::Detector* m_detector{algorithms::GeoSvc::instance().detector()};
};

} // namespace eicrecon
