// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#pragma once

#include <Pandora/Pandora.h>
#include <algorithms/algorithm.h>
#include <algorithms/geo.h>
#include <edm4eic/CalorimeterHitCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4eic/TrackSegmentCollection.h>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "PandoraCalorimeterLayers.h"
#include "PandoraCoordinates.h"
#include "PandoraPFAConfig.h"
#include "algorithms/interfaces/WithPodConfig.h"

namespace eicrecon {

/// Input: calorimeter hits + track projections
/// Output: reconstructed particles from PandoraPFA
using PandoraPFAAlgorithm = algorithms::Algorithm<
    algorithms::Input<edm4eic::CalorimeterHitCollection, // ECAL barrel imaging
                      edm4eic::CalorimeterHitCollection, // ECAL barrel ScFi
                      edm4eic::CalorimeterHitCollection, // ECAL backward endcap
                      edm4eic::CalorimeterHitCollection, // ECAL forward endcap
                      edm4eic::CalorimeterHitCollection, // HCAL barrel
                      edm4eic::CalorimeterHitCollection, // HCAL backward endcap
                      edm4eic::CalorimeterHitCollection, // HCAL forward endcap
                      edm4eic::CalorimeterHitCollection, // HCAL forward endcap insert
                      edm4eic::TrackSegmentCollection>,  // track projections
    algorithms::Output<edm4eic::ReconstructedParticleCollection>>;

// ============================================================================
// PandoraPFA particle-flow algorithm wrapper
// ============================================================================
/*! A JANA2-compatible algorithm wrapper around the PandoraSDK particle-flow
 *  framework.  One pandora::Pandora instance is owned per algorithm instance
 *  and set up once during init().
 *
 *  For each event, calorimeter hits and track projections are fed into
 *  Pandora via PandoraInputMapper, PandoraApi::ProcessEvent() is called,
 *  and the resulting PFOs are extracted by PandoraOutputMapper.
 */
class PandoraPFA : public PandoraPFAAlgorithm, public WithPodConfig<PandoraPFAConfig> {
public:
  PandoraPFA(std::string_view name)
      : PandoraPFAAlgorithm{name,
                            {"inputECalBarrelImagingHits", "inputECalBarrelScFiHits",
                             "inputECalEndcapNHits", "inputECalEndcapPHits", "inputHCalBarrelHits",
                             "inputHCalEndcapNHits", "inputHCalEndcapPHits",
                             "inputHCalEndcapPInsertHits", "inputTrackProjections"},
                            {"outputParticles"},
                            "PandoraPFA particle-flow algorithm"} {}

  /// Set up Pandora.
  /// @throws std::runtime_error if this fails, since there would be no particles without it.
  void init() final;

  /// Execute the algorithm for a single event.
  void process(const Input& input, const Output& output) const final;

private:
  const algorithms::GeoSvc& m_geo = algorithms::GeoSvc::instance();

  /// Load the settings file, with the configured overrides.
  void readSettings() const;

  std::optional<PandoraCalorimeterLayers> m_layers;
  std::optional<PandoraCoordinates> m_coordinates;

  /// The owned Pandora instance (one per algorithm instance).
  std::unique_ptr<pandora::Pandora> m_pandora;
}; // end PandoraPFA

} // namespace eicrecon
