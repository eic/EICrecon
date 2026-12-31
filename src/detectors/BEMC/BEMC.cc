// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2022 - 2025 Whitney Armstrong, Sylvester Joosten, Chao Peng, David Lawrence, Thomas Britton, Wouter Deconinck, Maria Zurek, Akshaya Vijay, Nathan Brei, Dmitry Kalinkin, Derek Anderson, Minho Kim

#include <Evaluator/DD4hepUnits.h>
#include <JANA/JApplication.h>
#include <JANA/JApplicationFwd.h>
#include <JANA/Utils/JTypeInfo.h>
#include <edm4eic/CalorimeterHitCollection.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/SimCalorimeterHit.h>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "algorithms/calorimetry/CalorimeterCALOROCRecoConfig.h"
#include "algorithms/calorimetry/CalorimeterCALOROCReadoutConfig.h"
#include "algorithms/calorimetry/CalorimeterHitDigiConfig.h"
#include "algorithms/calorimetry/EdepToNpeConversionConfig.h"
#include "algorithms/calorimetry/ImagingTopoClusterConfig.h"
#include "algorithms/calorimetry/SimCalorimeterHitProcessorConfig.h"
#include "algorithms/digi/CALOROCDigitizationConfig.h"
#include "algorithms/digi/PulseCombinerConfig.h"
#include "algorithms/digi/PulseGenerationConfig.h"
#include "algorithms/digi/PulseNoiseConfig.h"
#include "algorithms/meta/SubDivideFunctors.h"
#include "extensions/jana/JOmniFactoryGeneratorT.h"
#include "factories/calorimetry/CalorimeterClusterRecoCoG_factory.h"
#include "factories/calorimetry/CalorimeterClusterShape_factory.h"
#include "factories/calorimetry/CalorimeterEOverPCut_factory.h"
#include "factories/calorimetry/CalorimeterHitDigi_factory.h"
#include "factories/calorimetry/CalorimeterHitReco_factory.h"
#include "factories/calorimetry/CalorimeterCALOROCReco_factory.h"
#include "factories/calorimetry/CalorimeterCALOROCRecoLRMerger_factory.h"
#include "factories/calorimetry/CalorimeterHitToTrackerHit_factory.h"
#include "factories/calorimetry/CalorimeterIslandCluster_factory.h"
#include "factories/calorimetry/CalorimeterParticleIDBICPostML_factory.h"
#include "factories/calorimetry/CalorimeterParticleIDBICPreML_factory.h"
#include "factories/calorimetry/EdepToNpeConversion_factory.h"
#include "factories/calorimetry/EnergyPositionClusterMerger_factory.h"
#include "factories/calorimetry/ImagingClusterReco_factory.h"
#include "factories/calorimetry/ImagingTopoCluster_factory.h"
#include "factories/calorimetry/SimCalorimeterHitProcessor_factory.h"
#include "factories/calorimetry/TruthEnergyPositionClusterMerger_factory.h"
#include "factories/digi/CALOROCDigitization_factory.h"
#include "factories/digi/PulseCombiner_factory.h"
#include "factories/digi/PulseGeneration_factory.h"
#include "factories/digi/PulseNoise_factory.h"
#include "factories/meta/ONNXInference_factory.h"
#include "factories/reco/TrackClusterMatch_factory.h"
#include "factories/meta/SubDivideCollection_factory.h"

extern "C" {
void InitPlugin(JApplication* app) {

  using namespace eicrecon;

  InitJANAPlugin(app);

  // Make sure left and right use the same value
  decltype(SimCalorimeterHitProcessorConfig::attenuationParameters) EcalBarrelScFi_attPars = {
      0.416212, 747.39875 * edm4eic::unit::mm, 7521.88383 * edm4eic::unit::mm};
  decltype(SimCalorimeterHitProcessorConfig::hitMergeFields) EcalBarrelScFi_hitMergeFields = {
      "fiber", "z"};
  decltype(SimCalorimeterHitProcessorConfig::contributionMergeFields)
      EcalBarrelScFi_contributionMergeFields = {"fiber"};
  decltype(SimCalorimeterHitProcessorConfig::inversePropagationSpeed)
      EcalBarrelScFi_inversePropagationSpeed = {(1. / 160) * edm4eic::unit::ns / edm4eic::unit::mm};
  decltype(SimCalorimeterHitProcessorConfig::fixedTimeDelay) EcalBarrelScFi_fixedTimeDelay = {
      2 * edm4eic::unit::ns};
  decltype(SimCalorimeterHitProcessorConfig::timeWindow) EcalBarrelScFi_timeWindow = {
      100 * edm4eic::unit::ns};

  decltype(EdepToNpeConversionConfig::edep_to_npe_fields) EcalBarrelScFi_edep_to_npe_fields = {
      "layer"};
  decltype(EdepToNpeConversionConfig::edep_to_npe_filename) EcalBarrelScFi_edep_to_npe_filename = {
      "calibrations/bic_edepToNpe_layer.lut"};

  decltype(PulseGenerationConfig::pulse_shape_function) EcalBarrelScFi_pulse_shape_function = {
      "LandauPulse"};
  decltype(PulseGenerationConfig::pulse_shape_params) EcalBarrelScFi_pulse_shape_params = {
      55.37, 10 * edm4eic::unit::ns};
  decltype(PulseGenerationConfig::ignore_thres) EcalBarrelScFi_ignore_thres = {1};
  decltype(PulseGenerationConfig::timestep) EcalBarrelScFi_timestep = {0.5 * edm4eic::unit::ns};

  decltype(PulseCombinerConfig::combine_field) EcalBarrelScFi_combine_field           = {"grid"};
  decltype(PulseCombinerConfig::minimum_separation) EcalBarrelScFi_minimum_separation = {
      100 * edm4eic::unit::ns};
  // https://github.com/eic/snippets/tree/main/Calorimetery/ECalCalibration
  decltype(PulseNoiseConfig::poles) EcalBarrelScFi_poles                  = {5};
  decltype(PulseNoiseConfig::variance) EcalBarrelScFi_variance            = {1.0};
  decltype(PulseNoiseConfig::alpha) EcalBarrelScFi_alpha                  = {1.8};
  decltype(PulseNoiseConfig::scale) EcalBarrelScFi_scale                  = {0.35};
  decltype(PulseNoiseConfig::pedestal) EcalBarrelScFi_pedestal            = {6.1};
  decltype(CALOROCDigitizationConfig::adc_phase) EcalBarrelScFi_adc_phase = {10 *
                                                                             edm4eic::unit::ns};
  decltype(CALOROCDigitizationConfig::toa_thres) EcalBarrelScFi_toa_thres = {13.1};
  decltype(CALOROCDigitizationConfig::tot_thres) EcalBarrelScFi_tot_thres = {200};
  decltype(CalorimeterCALOROCReadoutConfig::capADC) EcalBarrelScFi_capADC = {1024};
  decltype(CalorimeterCALOROCReadoutConfig::dyRangeSingleGainADC)
      EcalBarrelScFi_dyRangeSingleGainADC = {250};
  decltype(CalorimeterCALOROCReadoutConfig::dyRangeHighGainADC) EcalBarrelScFi_dyRangeHighGainADC =
      {250};
  decltype(CalorimeterCALOROCReadoutConfig::dyRangeLowGainADC) EcalBarrelScFi_dyRangeLowGainADC = {
      2500};

  app->Add(new JOmniFactoryGeneratorT<SimCalorimeterHitProcessor_factory>(
      "EcalBarrelScFiPAttenuatedHits", {"EcalBarrelScFiHits"},
      {"EcalBarrelScFiPAttenuatedHits", "EcalBarrelScFiPAttenuatedHitContributions"},
      {
          .attenuationParameters            = EcalBarrelScFi_attPars,
          .readout                          = "EcalBarrelScFiHits",
          .attenuationReferencePositionName = "EcalBarrel_LightGuide_PositivePosZ",
          .hitMergeFields                   = EcalBarrelScFi_hitMergeFields,
          .contributionMergeFields          = EcalBarrelScFi_contributionMergeFields,
          .inversePropagationSpeed          = EcalBarrelScFi_inversePropagationSpeed,
          .fixedTimeDelay                   = EcalBarrelScFi_fixedTimeDelay,
          .timeWindow                       = EcalBarrelScFi_timeWindow,
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<SimCalorimeterHitProcessor_factory>(
      "EcalBarrelScFiNAttenuatedHits", {"EcalBarrelScFiHits"},
      {"EcalBarrelScFiNAttenuatedHits", "EcalBarrelScFiNAttenuatedHitContributions"},
      {
          .attenuationParameters            = EcalBarrelScFi_attPars,
          .readout                          = "EcalBarrelScFiHits",
          .attenuationReferencePositionName = "EcalBarrel_LightGuide_NegativePosZ",
          .hitMergeFields                   = EcalBarrelScFi_hitMergeFields,
          .contributionMergeFields          = EcalBarrelScFi_contributionMergeFields,
          .inversePropagationSpeed          = EcalBarrelScFi_inversePropagationSpeed,
          .fixedTimeDelay                   = EcalBarrelScFi_fixedTimeDelay,
          .timeWindow                       = EcalBarrelScFi_timeWindow,
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<EdepToNpeConversion_factory>(
      "EcalBarrelScFiPNpeHits", {"EventHeader", "EcalBarrelScFiPAttenuatedHits"},
      {"EcalBarrelScFiPNpeHits", "EcalBarrelScFiPNpeSources"},
      {
          .readout              = "EcalBarrelScFiHits",
          .edep_to_npe_fields   = EcalBarrelScFi_edep_to_npe_fields,
          .edep_to_npe_filename = EcalBarrelScFi_edep_to_npe_filename,
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<EdepToNpeConversion_factory>(
      "EcalBarrelScFiNNpeHits", {"EventHeader", "EcalBarrelScFiNAttenuatedHits"},
      {"EcalBarrelScFiNNpeHits", "EcalBarrelScFiNNpeSources"},
      {
          .readout              = "EcalBarrelScFiHits",
          .edep_to_npe_fields   = EcalBarrelScFi_edep_to_npe_fields,
          .edep_to_npe_filename = EcalBarrelScFi_edep_to_npe_filename,
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<PulseGeneration_factory<edm4hep::SimCalorimeterHit>>(
      "EcalBarrelScFiPPulses", {"EcalBarrelScFiPNpeHits", "EcalBarrelScFiPNpeSources"},
      {"EcalBarrelScFiPPulses"},
      {
          .pulse_shape_function = EcalBarrelScFi_pulse_shape_function,
          .pulse_shape_params   = EcalBarrelScFi_pulse_shape_params,
          .ignore_thres         = EcalBarrelScFi_ignore_thres,
          .timestep             = EcalBarrelScFi_timestep,
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<PulseGeneration_factory<edm4hep::SimCalorimeterHit>>(
      "EcalBarrelScFiNPulses", {"EcalBarrelScFiNNpeHits", "EcalBarrelScFiNNpeSources"},
      {"EcalBarrelScFiNPulses"},
      {
          .pulse_shape_function = EcalBarrelScFi_pulse_shape_function,
          .pulse_shape_params   = EcalBarrelScFi_pulse_shape_params,
          .ignore_thres         = EcalBarrelScFi_ignore_thres,
          .timestep             = EcalBarrelScFi_timestep,
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<PulseCombiner_factory>(
      "EcalBarrelScFiPCombinedPulses", {"EcalBarrelScFiPPulses"}, {"EcalBarrelScFiPCombinedPulses"},
      {
          .minimum_separation = EcalBarrelScFi_minimum_separation,
          .readout            = "EcalBarrelScFiHits",
          .combine_field      = EcalBarrelScFi_combine_field,
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<PulseCombiner_factory>(
      "EcalBarrelScFiNCombinedPulses", {"EcalBarrelScFiNPulses"}, {"EcalBarrelScFiNCombinedPulses"},
      {
          .minimum_separation = EcalBarrelScFi_minimum_separation,
          .readout            = "EcalBarrelScFiHits",
          .combine_field      = EcalBarrelScFi_combine_field,
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<PulseNoise_factory>(
      "EcalBarrelScFiPCombinedPulsesWithNoise", {"EventHeader", "EcalBarrelScFiPCombinedPulses"},
      {"EcalBarrelScFiPCombinedPulsesWithNoise"},
      {
          .poles    = EcalBarrelScFi_poles,
          .variance = EcalBarrelScFi_variance,
          .alpha    = EcalBarrelScFi_alpha,
          .scale    = EcalBarrelScFi_scale,
          .pedestal = EcalBarrelScFi_pedestal,
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<PulseNoise_factory>(
      "EcalBarrelScFiNCombinedPulsesWithNoise", {"EventHeader", "EcalBarrelScFiNCombinedPulses"},
      {"EcalBarrelScFiNCombinedPulsesWithNoise"},
      {
          .poles    = EcalBarrelScFi_poles,
          .variance = EcalBarrelScFi_variance,
          .alpha    = EcalBarrelScFi_alpha,
          .scale    = EcalBarrelScFi_scale,
          .pedestal = EcalBarrelScFi_pedestal,
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<CALOROCDigitization_factory>(
      "EcalBarrelScFiPCALOROCHits", {"EcalBarrelScFiPCombinedPulsesWithNoise"},
      {"EcalBarrelScFiPCALOROCHits", "EcalBarrelScFiPCALOROCPulses"},
      {
          .adc_phase = EcalBarrelScFi_adc_phase,
          .toa_thres = EcalBarrelScFi_toa_thres,
          .tot_thres = EcalBarrelScFi_tot_thres,
          .baseline  = EcalBarrelScFi_pedestal,
          .caloroc =
              {
                  .capADC               = EcalBarrelScFi_capADC,
                  .dyRangeSingleGainADC = EcalBarrelScFi_dyRangeSingleGainADC,
                  .dyRangeHighGainADC   = EcalBarrelScFi_dyRangeHighGainADC,
                  .dyRangeLowGainADC    = EcalBarrelScFi_dyRangeLowGainADC,
              },
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<CALOROCDigitization_factory>(
      "EcalBarrelScFiNCALOROCHits", {"EcalBarrelScFiNCombinedPulsesWithNoise"},
      {"EcalBarrelScFiNCALOROCHits", "EcalBarrelScFiNCALOROCPulses"},
      {
          .adc_phase = EcalBarrelScFi_adc_phase,
          .toa_thres = EcalBarrelScFi_toa_thres,
          .tot_thres = EcalBarrelScFi_tot_thres,
          .baseline  = EcalBarrelScFi_pedestal,
          .caloroc =
              {
                  .capADC               = EcalBarrelScFi_capADC,
                  .dyRangeSingleGainADC = EcalBarrelScFi_dyRangeSingleGainADC,
                  .dyRangeHighGainADC   = EcalBarrelScFi_dyRangeHighGainADC,
                  .dyRangeLowGainADC    = EcalBarrelScFi_dyRangeLowGainADC,
              },
      },
      app // TODO: Remove me once fixed
      ));

  // Both ends use the same calibration
  CalorimeterCALOROCRecoConfig EcalBarrelScFi_CALOROCRecoConfig{
      .readout        = "EcalBarrelScFiHits",
      .layerField     = "layer",
      .sectorField    = "sector",
      .localDetFields = {"system", "sector"},
      // here we want to use grid center position (XY) but keeps the z information from fiber-segment
      // the z is then estimated from timing in CalorimeterCALOROCRecoLRMerger
      .maskPos       = "xy",
      .maskPosFields = {"fiber", "z"},
      .calorocType   = "1B",
      .caloroc =
          {
              .time_window = 25 * edm4eic::unit::ns,
              .capADC      = EcalBarrelScFi_capADC,
              .capTOA      = 1024,
              .dyRangeTOA  = 25 * edm4eic::unit::ns,
          },
      .pedestalADC =
          EcalBarrelScFi_pedestal / EcalBarrelScFi_dyRangeLowGainADC * EcalBarrelScFi_capADC,
      .edep_to_npe_filename = EcalBarrelScFi_edep_to_npe_filename,
      .edep_to_npe_fields   = EcalBarrelScFi_edep_to_npe_fields,
      .timeWalkCor          = true,
      .highGainDR           = 1023,
      .gainRatio            = EcalBarrelScFi_dyRangeLowGainADC / EcalBarrelScFi_dyRangeHighGainADC,
      // See https://github.com/eic/snippets/tree/main/Calorimetery/ECalCalibration
      .timeWalkCorrectionParameters = {-13.7915, 33.5238, 3.15088, -0.313885},
      .slope                        = 13.02,
      .intercept                    = 0,
  };

  app->Add(new JOmniFactoryGeneratorT<CalorimeterCALOROCReco_factory>(
      "EcalBarrelScFiPCalibration", {"EcalBarrelScFiPNpeHits", "EcalBarrelScFiPCALOROCHits"},
      {"EcalBarrelScFiPRecHits", "EcalBarrelScFiPRawHits"}, EcalBarrelScFi_CALOROCRecoConfig, app));
  app->Add(new JOmniFactoryGeneratorT<CalorimeterCALOROCReco_factory>(
      "EcalBarrelScFiNCalibration", {"EcalBarrelScFiNNpeHits", "EcalBarrelScFiNCALOROCHits"},
      {"EcalBarrelScFiNRecHits", "EcalBarrelScFiNRawHits"}, EcalBarrelScFi_CALOROCRecoConfig, app));

  app->Add(new JOmniFactoryGeneratorT<CalorimeterCALOROCRecoLRMerger_factory>(
      "EcalBarrelScFiCalibration",
      {"EcalBarrelScFiPRecHits", "EcalBarrelScFiNRecHits", "EcalBarrelScFiPNpeHits",
       "EcalBarrelScFiNNpeHits"},
      {"EcalBarrelScFiRecHits", "EcalBarrelScFiRawHits", "EcalBarrelScFiRawHitLinks",
       "EcalBarrelScFiRawHitAssociations"},
      {
          .readout                             = "EcalBarrelScFiHits",
          .localDetFields                      = {"system", "sector"},
          .useNpeHitPos                        = false,
          .attenuationReferencePositionNamePos = "EcalBarrel_LightGuide_PositivePosZ",
          .attenuationReferencePositionNameNeg = "EcalBarrel_LightGuide_NegativePosZ",
          .attenuationParameters               = EcalBarrelScFi_attPars,
          .lightSpeedParameters                = {-417.8 * edm4eic::unit::mm,
                                                  83.3221 * edm4eic::unit::mm / edm4eic::unit::ns},
      },
      app));

  app->Add(new JOmniFactoryGeneratorT<CalorimeterIslandCluster_factory>(
      "EcalBarrelScFiProtoClusters", {"EcalBarrelScFiRecHits"}, {"EcalBarrelScFiProtoClusters"},
      {
          .adjacencyMatrix{},
          .peakNeighbourhoodMatrix{},
          .readout{},
          .sectorDist = 80. * dd4hep::mm, // across sectors: same reach as localDistXZ
          .localDistXY{},
          .localDistXZ = {80 * dd4hep::mm, 80 * dd4hep::mm},
          .localDistYZ{},
          .globalDistRPhi{},
          .globalDistEtaPhi{},
          .dimScaledLocalDistXY{},
          .splitCluster         = false,
          .minClusterHitEdep    = 5.0 * dd4hep::MeV,
          .minClusterCenterEdep = 100.0 * dd4hep::MeV,
          .transverseEnergyProfileMetric{},
          .transverseEnergyProfileScale{},
          .transverseEnergyProfileScaleUnits{},
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<CalorimeterClusterRecoCoG_factory>(
      "EcalBarrelScFiClustersWithoutShapes",
      {
          "EcalBarrelScFiProtoClusters",     // edm4eic::ProtoClusterCollection
          "EcalBarrelScFiRawHitLinks",       // edm4eic::MCRecoCalorimeterHitLink
          "EcalBarrelScFiRawHitAssociations" // edm4eic::MCRecoCalorimeterHitAssociation
      },
      {"EcalBarrelScFiClustersWithoutShapes", // edm4eic::Cluster
       "EcalBarrelScFiClusterLinksWithoutShapes",
       "EcalBarrelScFiClusterAssociationsWithoutShapes"}, // edm4eic::MCRecoClusterParticleAssociation
      {.energyWeight = "log", .sampFrac = 1.0, .logWeightBase = 6.2, .enableEtaBounds = false},
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<CalorimeterClusterShape_factory>(
      "EcalBarrelScFiClusters",
      {"EcalBarrelScFiClustersWithoutShapes", "EcalBarrelScFiClusterLinksWithoutShapes"},
      {"EcalBarrelScFiClusters", "EcalBarrelScFiClusterLinks", "EcalBarrelScFiClusterAssociations"},
      {.longitudinalShowerInfoAvailable = true, .energyWeight = "log", .logWeightBase = 6.2}, app));

  // Imaging TopoClustering on ScFi
  app->Add(new JOmniFactoryGeneratorT<ImagingTopoCluster_factory>(
      "EcalBarrelScFiProtoTopoClusters", {"EcalBarrelScFiRecHits"},
      {"EcalBarrelScFiProtoTopoClusters"},
      {
          .neighbourLayersRange = 2, //  # id diff for adjacent layer
          .sameLayerDistXYZ     = {80.0 * dd4hep::mm, 80.0 * dd4hep::mm,
                                   40.0 * dd4hep::mm}, //  # same layer
          .diffLayerDistXYZ     = {80.0 * dd4hep::mm, 80.0 * dd4hep::mm, 40.0 * dd4hep::mm},
          .sameLayerMode        = eicrecon::ImagingTopoClusterConfig::ELayerMode::xyz,
          .diffLayerMode        = eicrecon::ImagingTopoClusterConfig::ELayerMode::xyz,
          .sectorDist           = 5.0 * dd4hep::cm,
          .minClusterHitEdep    = 0,
          .minClusterCenterEdep = 0,
          .minClusterEdep       = 100 * dd4hep::MeV,
          .minClusterNhits      = 4,

      },
      app // TODO: Remove me once fixed
      ));

  app->Add(new JOmniFactoryGeneratorT<CalorimeterClusterRecoCoG_factory>(
      "EcalBarrelScFiTopoClustersWithoutShapes",
      {"EcalBarrelScFiProtoTopoClusters",         // edm4eic::ProtoClusterCollection
       "EcalBarrelScFiRawHitLinks",               // edm4eic::MCRecoCalorimeterHitLink
       "EcalBarrelScFiRawHitAssociations"},       // edm4eic::MCRecoCalorimeterHitAssociation
      {"EcalBarrelScFiTopoClustersWithoutShapes", // edm4eic::Cluster
       "EcalBarrelScFiTopoClusterLinksWithoutShapes",
       "EcalBarrelScFiTopoClusterAssociationsWithoutShapes"}, // edm4eic::MCRecoClusterParticleAssociation
      {.energyWeight = "log", .sampFrac = 1.0, .logWeightBase = 6.2, .enableEtaBounds = false},
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<CalorimeterClusterShape_factory>(
      "EcalBarrelScFiTopoClusters",
      {"EcalBarrelScFiTopoClustersWithoutShapes", "EcalBarrelScFiTopoClusterLinksWithoutShapes"},
      {"EcalBarrelScFiTopoClusters", "EcalBarrelScFiTopoClusterLinks",
       "EcalBarrelScFiTopoClusterAssociations"},
      {.longitudinalShowerInfoAvailable = true, .energyWeight = "log", .logWeightBase = 6.2}, app));

  // Make sure digi and reco use the same value
  decltype(SimCalorimeterHitProcessorConfig::timeWindow) EcalBarrelImaging_timeWindow = {
      100 * edm4eic::unit::ns};

  decltype(CalorimeterHitDigiConfig::capADC) EcalBarrelImaging_capADC = 8192; //8192,  13bit ADC
  decltype(CalorimeterHitDigiConfig::dyRangeADC) EcalBarrelImaging_dyRangeADC = 3 * dd4hep::MeV;
  decltype(CalorimeterHitDigiConfig::pedMeanADC) EcalBarrelImaging_pedMeanADC =
      14; // Noise floor at 5 keV: 8192 / 3 * 0.005
  decltype(CalorimeterHitDigiConfig::pedSigmaADC) EcalBarrelImaging_pedSigmaADC =
      5; // Upper limit for sigma for AstroPix
  decltype(CalorimeterHitDigiConfig::resolutionTDC) EcalBarrelImaging_resolutionTDC =
      3.25 * dd4hep::nanosecond;
  app->Add(new JOmniFactoryGeneratorT<SimCalorimeterHitProcessor_factory>(
      "EcalBarrelImagingProcessedHits", {"EcalBarrelImagingHits"},
      {"EcalBarrelImagingProcessedHits", "EcalBarrelImagingProcessedHitContributions"},
      {
          .readout    = "EcalBarrelImagingHits",
          .timeWindow = EcalBarrelImaging_timeWindow,
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<CalorimeterHitDigi_factory>(
      "EcalBarrelImagingRawHits", {"EventHeader", "EcalBarrelImagingProcessedHits"},
      {"EcalBarrelImagingRawHits", "EcalBarrelImagingRawHitLinks",
       "EcalBarrelImagingRawHitAssociations"},
      {
          .eRes          = {0.0 * sqrt(dd4hep::GeV), 0.02, 0.0 * dd4hep::GeV},
          .tRes          = 0.0 * dd4hep::ns,
          .capADC        = EcalBarrelImaging_capADC,
          .dyRangeADC    = EcalBarrelImaging_dyRangeADC,
          .pedMeanADC    = EcalBarrelImaging_pedMeanADC,
          .pedSigmaADC   = EcalBarrelImaging_pedSigmaADC,
          .resolutionTDC = EcalBarrelImaging_resolutionTDC,
          .corrMeanScale = "1.0",
          .readout       = "EcalBarrelImagingHits",
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<CalorimeterHitReco_factory>(
      "EcalBarrelImagingRecHits", {"EcalBarrelImagingRawHits"}, {"EcalBarrelImagingRecHits"},
      {
          .capADC          = EcalBarrelImaging_capADC,
          .dyRangeADC      = EcalBarrelImaging_dyRangeADC,
          .pedMeanADC      = EcalBarrelImaging_pedMeanADC,
          .pedSigmaADC     = EcalBarrelImaging_pedSigmaADC, // not needed; use only thresholdValue
          .resolutionTDC   = EcalBarrelImaging_resolutionTDC,
          .thresholdFactor = 0.0, // use only thresholdValue
          .thresholdValue  = 41,  // 8192 ADC counts/3 MeV * 0.015 MeV (desired threshold) = 41
          .sampFrac        = "0.00429453",
          .readout         = "EcalBarrelImagingHits",
          .layerField      = "layer",
          .sectorField     = "sector",
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<SubDivideCollection_factory<edm4eic::CalorimeterHit>>(
      "EcalBarrelImaging1stLayerRecHits", {"EcalBarrelImagingRecHits"},
      {"EcalBarrelImaging1stLayerRecHits"},
      {
          .function = ValueSplit<&edm4eic::CalorimeterHit::getLayer>{{{1}}},
      },
      app));
  app->Add(new JOmniFactoryGeneratorT<CalorimeterHitToTrackerHit_factory>(
      "EcalBarrelImagingTrackerRecHits", {"EcalBarrelImaging1stLayerRecHits"},
      {"EcalBarrelImagingTrackerRecHits"},
      {
          .timeError = 20 * edm4eic::unit::ns, // AstroPix sigma_t
      },
      app));
  app->Add(new JOmniFactoryGeneratorT<ImagingTopoCluster_factory>(
      "EcalBarrelImagingProtoClusters", {"EcalBarrelImagingRecHits"},
      {"EcalBarrelImagingProtoClusters"},
      {
          .neighbourLayersRange = 2, //  # id diff for adjacent layer
          .sameLayerDistTZ      = {2.0 * dd4hep::mm, 2 * dd4hep::mm},     //  # same layer
          .diffLayerDistEtaPhi  = {10 * dd4hep::mrad, 10 * dd4hep::mrad}, //  # adjacent layer
          .sameLayerMode        = eicrecon::ImagingTopoClusterConfig::ELayerMode::tz,
          .diffLayerMode        = eicrecon::ImagingTopoClusterConfig::ELayerMode::etaphi,
          .sectorDist           = 3.0 * dd4hep::cm,
          .minClusterHitEdep    = 0,
          .minClusterCenterEdep = 0,
          .minClusterEdep       = 100 * dd4hep::MeV,
          .minClusterNhits      = 10,
      },
      app // TODO: Remove me once fixed
      ));

  app->Add(new JOmniFactoryGeneratorT<ImagingClusterReco_factory>(
      "EcalBarrelImagingClustersWithoutShapes",
      {"EcalBarrelImagingProtoClusters", "EcalBarrelImagingRawHitLinks",
       "EcalBarrelImagingRawHitAssociations"},
      {"EcalBarrelImagingClustersWithoutShapes", "EcalBarrelImagingClusterLinksWithoutShapes",
       "EcalBarrelImagingClusterAssociationsWithoutShapes", "EcalBarrelImagingLayers"},
      {
          .trackStopLayer = 6,
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<CalorimeterClusterShape_factory>(
      "EcalBarrelImagingClusters",
      {"EcalBarrelImagingClustersWithoutShapes", "EcalBarrelImagingClusterLinksWithoutShapes"},
      {"EcalBarrelImagingClusters", "EcalBarrelImagingClusterLinks",
       "EcalBarrelImagingClusterAssociations"},
      {.longitudinalShowerInfoAvailable = false, .energyWeight = "log", .logWeightBase = 6.2},
      app));

  // BIC electron/pion identification: track--SciFi E/p preselection.
  app->Add(new JOmniFactoryGeneratorT<TrackClusterMatch_factory>(
      "EcalBarrelScFiTrackClusterMatches",
      {"CalorimeterTrackProjections", "EcalBarrelScFiClusters"},
      {"EcalBarrelScFiTrackClusterMatches"}, {.calo_id = "EcalBarrel_ID"}, app));

  app->Add(new JOmniFactoryGeneratorT<CalorimeterEOverPCut_factory>(
      "EcalBarrelScFiEOverPCut",
      {"EcalBarrelScFiClusters", "EcalBarrelScFiTrackClusterMatches", "EcalBarrelScFiClusterLinks",
       "EcalBarrelScFiRecHits"},
      {"EcalBarrelScFiEOverPClusters", "EcalBarrelScFiEOverPTrackClusterLinks",
       "EcalBarrelScFiEOverPClusterLinks", "EcalBarrelScFiEOverPParticleIDs"},
      {.eOverPCut = 0.7403, .maxLayer = 8, .readout = "EcalBarrelScFiHits", .layerField = "layer"},
      app));

  app->Add(new JOmniFactoryGeneratorT<EnergyPositionClusterMerger_factory>(
      "EcalBarrelClustersWithoutShapes",
      {"EcalBarrelScFiClusters", "EcalBarrelScFiClusterLinks", "EcalBarrelImagingClusters",
       "EcalBarrelImagingClusterLinks"},
      {"EcalBarrelClustersWithoutShapes", "EcalBarrelClusterLinksWithoutShapes",
       "EcalBarrelClusterAssociationsWithoutShapes"},
      {
          .energyRelTolerance = 0.5,
          .phiTolerance       = 0.1,
          .etaTolerance       = 0.2,
      },
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<CalorimeterClusterShape_factory>(
      "EcalBarrelClusters",
      {"EcalBarrelClustersWithoutShapes", "EcalBarrelClusterLinksWithoutShapes"},
      {"EcalBarrelClusters", "EcalBarrelClusterLinks", "EcalBarrelClusterAssociations"},
      {.longitudinalShowerInfoAvailable = true, .energyWeight = "log", .logWeightBase = 6.2}, app));

  // Reuse the established BEMC energy/position compatibility criteria to
  // associate E/p-selected SciFi clusters with imaging clusters for the CNN.
  app->Add(new JOmniFactoryGeneratorT<EnergyPositionClusterMerger_factory>(
      "EcalBarrelEOverPClusters",
      {"EcalBarrelScFiEOverPClusters", "EcalBarrelScFiEOverPClusterLinks",
       "EcalBarrelImagingClusters", "EcalBarrelImagingClusterLinks"},
      {"EcalBarrelEOverPClusters", "EcalBarrelEOverPClusterLinks",
       "EcalBarrelEOverPClusterAssociations"},
      {
          .energyRelTolerance = 0.5,
          .phiTolerance       = 0.1,
          .etaTolerance       = 0.2,
      },
      app));

  app->Add(new JOmniFactoryGeneratorT<CalorimeterParticleIDBICPreML_factory>(
      "EcalBarrelBICParticleIDPreML",
      {"EcalBarrelEOverPClusters", "EcalBarrelImagingClusters", "EcalBarrelScFiEOverPClusters"},
      {"EcalBarrelBICParticleIDInputFeatures"}, {.nLayers = 18, .nHits = 50, .scifiLayerOffset = 6},
      app));

  app->Add(new JOmniFactoryGeneratorT<ONNXInference_factory>(
      "EcalBarrelBICParticleIDInference", {"EcalBarrelBICParticleIDInputFeatures"},
      {"EcalBarrelBICParticleIDOutputProbabilities"},
      {.modelPath = "calibrations/onnx/EcalBarrel_pi_rejection.onnx"}, app));

  app->Add(new JOmniFactoryGeneratorT<CalorimeterParticleIDBICPostML_factory>(
      "EcalBarrelBICParticleIDPostML",
      {"EcalBarrelClusters", "EcalBarrelClusterLinks", "EcalBarrelEOverPClusters",
       "EcalBarrelImagingClusters", "EcalBarrelScFiClusters", "EcalBarrelScFiEOverPClusters",
       "EcalBarrelBICParticleIDOutputProbabilities"},
      {"EcalBarrelClustersWithBICPID", "EcalBarrelClustersWithBICPIDLinks",
       "EcalBarrelBICParticleIDs"},
      app));
  app->Add(new JOmniFactoryGeneratorT<TruthEnergyPositionClusterMerger_factory>(
      "EcalBarrelTruthClustersWithoutShapes",
      {"MCParticles", "EcalBarrelScFiClusters", "EcalBarrelScFiClusterAssociations",
       "EcalBarrelImagingClusters", "EcalBarrelImagingClusterAssociations"},
      {"EcalBarrelTruthClustersWithoutShapes", "EcalBarrelTruthClusterLinksWithoutShapes",
       "EcalBarrelTruthClusterAssociationsWithoutShapes"},
      app // TODO: Remove me once fixed
      ));
  app->Add(new JOmniFactoryGeneratorT<CalorimeterClusterShape_factory>(
      "EcalBarrelTruthClusters",
      {"EcalBarrelTruthClustersWithoutShapes", "EcalBarrelTruthClusterLinksWithoutShapes"},
      {"EcalBarrelTruthClusters", "EcalBarrelTruthClusterLinks",
       "EcalBarrelTruthClusterAssociations"},
      {.longitudinalShowerInfoAvailable = true, .energyWeight = "log", .logWeightBase = 6.2}, app));
}
}
