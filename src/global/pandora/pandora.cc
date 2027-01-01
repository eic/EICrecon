// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#include <JANA/JApplicationFwd.h>
#include <JANA/Utils/JTypeInfo.h>
#include <string>
#include <vector>

#include "algorithms/pandora/PandoraPFAConfig.h"
#include "extensions/jana/JOmniFactoryGeneratorT.h"
#include "factories/pandora/PandoraPFA_factory.h"

extern "C" {

void InitPlugin(JApplication* app) {

  using namespace eicrecon;

  InitJANAPlugin(app);

  // ====================================================================
  // PandoraPFA: Pandora-based particle flow analysis
  // ====================================================================

  app->Add(new JOmniFactoryGeneratorT<PandoraPFA_factory>(
      "PandoraPFAParticles",
      {"EcalBarrelImagingRecHits", "EcalBarrelScFiRecHits", "EcalEndcapNRecHits",
       "EcalEndcapPRecHits", "HcalBarrelRecHits", "HcalEndcapNRecHits", "LFHCALRecHits",
       "HcalEndcapPInsertRecHits", "CalorimeterTrackProjections"},
      {"PandoraPFAParticles"},
      {
          .settingsOverrides = {},
          // Ordered from the inside to the outside. Calorimeters which are read out in one depth
          // have one layer.
          .calorimeters =
              {
                  // One layer for each AstroPix tray and the ScFi/Pb row behind it
                  {.id             = "EcalBarrel_ID",
                   .region         = PandoraCaloRegion::BARREL,
                   .front          = "EcalBarrel_rmin",
                   .acceptanceMin  = "-EcalBarrel_LightGuide_zmin",
                   .acceptanceMax  = "EcalBarrel_LightGuide_zmax",
                   .layerThickness = "39*mm",
                   .nLayers        = 9},
                  {.id             = "HcalBarrel_ID",
                   .region         = PandoraCaloRegion::BARREL,
                   .front          = "HcalBarrel_rmin",
                   .acceptanceMin  = "-HcalBarrelBackward_zmax",
                   .acceptanceMax  = "HcalBarrelForward_zmax",
                   .layerThickness = "HcalBarrel_rmax-HcalBarrel_rmin",
                   .nLayers        = 1},
                  {.id             = "EcalEndcapN_ID",
                   .region         = PandoraCaloRegion::BACKWARD_ENDCAP,
                   .front          = "EcalEndcapN_zmin",
                   .acceptanceMin  = "0",
                   .acceptanceMax  = "EcalEndcapN_rmax",
                   .layerThickness = "EcalEndcapN_length",
                   .nLayers        = 1},
                  {.id             = "HcalEndcapN_ID",
                   .region         = PandoraCaloRegion::BACKWARD_ENDCAP,
                   .front          = "HcalEndcapN_zmin",
                   .acceptanceMin  = "0",
                   .acceptanceMax  = "HcalEndcapN_rmax",
                   .layerThickness = "65*mm",
                   .nLayers        = 11},
                  {.id             = "EcalEndcapP_ID",
                   .region         = PandoraCaloRegion::FORWARD_ENDCAP,
                   .front          = "EcalEndcapP_zmin",
                   .acceptanceMin  = "0",
                   .acceptanceMax  = "EcalEndcapP_rmax",
                   .layerThickness = "EcalEndcapP_length",
                   .nLayers        = 1},
                  // Also covers the insert, which has the same front face
                  {.id             = "LFHCAL_ID",
                   .region         = PandoraCaloRegion::FORWARD_ENDCAP,
                   .front          = "LFHCAL_zmin",
                   .acceptanceMin  = "0",
                   .acceptanceMax  = "LFHCAL_rmax",
                   .layerThickness = "102.5*mm",
                   .nLayers        = 13},
              },
          // MIP energies are the median per hit for simulated 5 GeV muons or, in the electromagnetic
          // endcaps where muons share their energy between cells, approximately that per muon. The
          // imaging and ScFi layers are both calibrated to the full shower energy, so only the
          // ScFi energy is counted. The cell sizes in the barrel are larger than the cells, since
          // photon showers are otherwise split. The material is that of one pseudo-layer.
          .ecalBarrelImaging = {.mipEnergy          = 0.039,
                                .energyScale        = 0.0,
                                .cellSize           = 20.,
                                .radiationLengths   = 1.9,
                                .interactionLengths = 0.09},
          .ecalBarrelScFi    = {.mipEnergy          = 0.017,
                                .energyScale        = 1.0,
                                .cellSize           = 50.,
                                .radiationLengths   = 1.9,
                                .interactionLengths = 0.09},
          .ecalEndcapN       = {.mipEnergy          = 0.20,
                                .energyScale        = 1.0,
                                .cellSize           = 0.,
                                .radiationLengths   = 22.5,
                                .interactionLengths = 0.97},
          .ecalEndcapP       = {.mipEnergy          = 0.20,
                                .energyScale        = 1.0,
                                .cellSize           = 0.,
                                .radiationLengths   = 23.0,
                                .interactionLengths = 1.03},
          .hcalBarrel        = {.mipEnergy          = 0.33,
                                .energyScale        = 1.0,
                                .cellSize           = 100.,
                                .radiationLengths   = 36.0,
                                .interactionLengths = 3.8},
          .hcalEndcapN       = {.mipEnergy          = 0.47,
                                .energyScale        = 1.0,
                                .cellSize           = 0.,
                                .radiationLengths   = 2.1,
                                .interactionLengths = 0.24},
          .hcalEndcapP       = {.mipEnergy          = 0.09,
                                .energyScale        = 1.0,
                                .cellSize           = 0.,
                                .radiationLengths   = 4.2,
                                .interactionLengths = 0.46},
          // The sampling fraction is only corrected for in the clusters, not in the hits
          .hcalEndcapPInsert = {.mipEnergy          = 0.0005,
                                .energyScale        = 1.0 / 0.0257,
                                .cellSize           = 0.,
                                .radiationLengths   = 4.2,
                                .interactionLengths = 0.46},
      },
      app));
}
} // extern "C"
