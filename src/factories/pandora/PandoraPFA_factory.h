// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "algorithms/pandora/PandoraPFA.h"
#include "algorithms/pandora/PandoraPFAConfig.h"
#include "extensions/jana/JOmniFactory.h"

namespace eicrecon {

class PandoraPFA_factory : public JOmniFactory<PandoraPFA_factory, PandoraPFAConfig> {
public:
  using AlgoT = eicrecon::PandoraPFA;

private:
  std::unique_ptr<AlgoT> m_algo;

  // Calorimeter hit inputs
  PodioInput<edm4eic::CalorimeterHit> m_ecal_barrel_imaging_input{this};
  PodioInput<edm4eic::CalorimeterHit> m_ecal_barrel_scfi_input{this};
  PodioInput<edm4eic::CalorimeterHit> m_ecal_endcap_n_input{this};
  PodioInput<edm4eic::CalorimeterHit> m_ecal_endcap_p_input{this};
  PodioInput<edm4eic::CalorimeterHit> m_hcal_barrel_input{this};
  PodioInput<edm4eic::CalorimeterHit> m_hcal_endcap_n_input{this};
  PodioInput<edm4eic::CalorimeterHit> m_hcal_endcap_p_input{this};
  PodioInput<edm4eic::CalorimeterHit> m_hcal_endcap_p_insert_input{this};

  // Track projections input
  PodioInput<edm4eic::TrackSegment> m_track_segment_input{this};

  // Output particles
  PodioOutput<edm4eic::ReconstructedParticle> m_particles_output{this};

  // Pandora settings
  ParameterRef<std::string> m_pandoraSettingsFile{
      this, "pandoraSettingsFile", config().pandoraSettingsFile,
      "Pandora settings XML file; relative to the working directory or the installed settings"};
  ParameterRef<std::vector<std::string>> m_settingsOverrides{
      this, "settingsOverrides", config().settingsOverrides,
      "Changes to the Pandora settings, as Section/Parameter=value"};

  // Parameters for each of the calorimeter hit inputs
  struct CaloHitParameters {
    ParameterRef<double> mipEnergy;
    ParameterRef<double> energyScale;
    ParameterRef<double> cellSize;
    ParameterRef<double> radiationLengths;
    ParameterRef<double> interactionLengths;

    CaloHitParameters(PandoraPFA_factory* owner, const std::string& name, PandoraCaloHitConfig& cfg)
        : mipEnergy{owner, name + "MipEnergy", cfg.mipEnergy, "energy of a MIP in one cell [GeV]"}
        , energyScale{owner, name + "EnergyScale", cfg.energyScale,
                      "factor for the energy which is counted in clusters"}
        , cellSize{owner, name + "CellSize", cfg.cellSize,
                   "transverse cell size [mm], or 0 for the hit dimensions"}
        , radiationLengths{owner, name + "RadiationLengths", cfg.radiationLengths,
                           "material in one cell [X0]"}
        , interactionLengths{owner, name + "InteractionLengths", cfg.interactionLengths,
                             "material in one cell [lambda]"} {}
  };
  CaloHitParameters m_ecalBarrelImaging{this, "ecalBarrelImaging", config().ecalBarrelImaging};
  CaloHitParameters m_ecalBarrelScFi{this, "ecalBarrelScFi", config().ecalBarrelScFi};
  CaloHitParameters m_ecalEndcapN{this, "ecalEndcapN", config().ecalEndcapN};
  CaloHitParameters m_ecalEndcapP{this, "ecalEndcapP", config().ecalEndcapP};
  CaloHitParameters m_hcalBarrel{this, "hcalBarrel", config().hcalBarrel};
  CaloHitParameters m_hcalEndcapN{this, "hcalEndcapN", config().hcalEndcapN};
  CaloHitParameters m_hcalEndcapP{this, "hcalEndcapP", config().hcalEndcapP};
  CaloHitParameters m_hcalEndcapPInsert{this, "hcalEndcapPInsert", config().hcalEndcapPInsert};

public:
  void Configure() {
    m_algo = std::make_unique<AlgoT>(GetPrefix());
    m_algo->level(static_cast<algorithms::LogLevel>(logger()->level()));
    m_algo->applyConfig(config());
    m_algo->init();
  }

  void Process(int32_t /*run_number*/, uint64_t /*event_number*/) {
    m_algo->process({m_ecal_barrel_imaging_input(), m_ecal_barrel_scfi_input(),
                     m_ecal_endcap_n_input(), m_ecal_endcap_p_input(), m_hcal_barrel_input(),
                     m_hcal_endcap_n_input(), m_hcal_endcap_p_input(),
                     m_hcal_endcap_p_insert_input(), m_track_segment_input()},
                    {m_particles_output().get()});
  }
}; // end PandoraPFA_factory

} // namespace eicrecon
