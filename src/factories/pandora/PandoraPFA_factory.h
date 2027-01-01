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
      "Further changes to the Pandora settings, as Section/Parameter=value"};

  // Values for the Pandora settings, which replace those in the settings file. The names are
  // those of the section and the parameter in the settings file.
  ParameterRef<double> m_emShowerIdMaxHadronicFraction{
      this, "EmShowerId:MaxHadronicFraction", config().emShowerId.maxHadronicFraction,
      "largest fraction of the energy in hadronic calorimeters, for a photon"};
  ParameterRef<double> m_electronIdMaxHadronicFraction{
      this, "ElectronId:MaxHadronicFraction", config().electronId.maxHadronicFraction,
      "largest fraction of the energy in hadronic calorimeters, for an electron"};
  ParameterRef<double> m_electronIdMinEnergyOverMomentum{this, "ElectronId:MinEnergyOverMomentum",
                                                         config().electronId.minEnergyOverMomentum,
                                                         "smallest E/p of an electron"};
  ParameterRef<double> m_electronIdMaxEnergyOverMomentum{this, "ElectronId:MaxEnergyOverMomentum",
                                                         config().electronId.maxEnergyOverMomentum,
                                                         "largest E/p of an electron"};
  ParameterRef<unsigned int> m_coneClusteringLayersToStepBackFine{
      this, "ConeClustering:LayersToStepBackFine", config().coneClustering.layersToStepBackFine,
      "layers to look back for a cluster, electromagnetic"};
  ParameterRef<unsigned int> m_coneClusteringLayersToStepBackCoarse{
      this, "ConeClustering:LayersToStepBackCoarse", config().coneClustering.layersToStepBackCoarse,
      "layers to look back for a cluster, hadronic"};
  ParameterRef<double> m_coneClusteringSameLayerPadWidthsFine{
      this, "ConeClustering:SameLayerPadWidthsFine", config().coneClustering.sameLayerPadWidthsFine,
      "distance to a hit in the same layer [cells], electromagnetic"};
  ParameterRef<double> m_coneClusteringSameLayerPadWidthsCoarse{
      this, "ConeClustering:SameLayerPadWidthsCoarse",
      config().coneClustering.sameLayerPadWidthsCoarse,
      "distance to a hit in the same layer [cells], hadronic"};
  ParameterRef<double> m_coneClusteringConeApproachMaxSeparation{
      this, "ConeClustering:ConeApproachMaxSeparation",
      config().coneClustering.coneApproachMaxSeparation,
      "largest distance between a hit and a cluster [mm]"};
  ParameterRef<double> m_coneClusteringMaxClusterDirProjection{
      this, "ConeClustering:MaxClusterDirProjection",
      config().coneClustering.maxClusterDirProjection,
      "largest distance along the cluster direction [mm]"};
  ParameterRef<double> m_coneClusteringMinClusterDirProjection{
      this, "ConeClustering:MinClusterDirProjection",
      config().coneClustering.minClusterDirProjection,
      "smallest distance along the cluster direction [mm]"};
  ParameterRef<double> m_coneClusteringTanConeAngleFine{
      this, "ConeClustering:TanConeAngleFine", config().coneClustering.tanConeAngleFine,
      "tangent of the cone half-angle, electromagnetic"};
  ParameterRef<double> m_coneClusteringTanConeAngleCoarse{
      this, "ConeClustering:TanConeAngleCoarse", config().coneClustering.tanConeAngleCoarse,
      "tangent of the cone half-angle, hadronic"};
  ParameterRef<double> m_coneClusteringAdditionalPadWidthsFine{
      this, "ConeClustering:AdditionalPadWidthsFine",
      config().coneClustering.additionalPadWidthsFine,
      "width added to the cone [cells], electromagnetic"};
  ParameterRef<double> m_coneClusteringAdditionalPadWidthsCoarse{
      this, "ConeClustering:AdditionalPadWidthsCoarse",
      config().coneClustering.additionalPadWidthsCoarse,
      "width added to the cone [cells], hadronic"};
  ParameterRef<double> m_coneClusteringMaxTrackSeedSeparation{
      this, "ConeClustering:MaxTrackSeedSeparation", config().coneClustering.maxTrackSeedSeparation,
      "largest distance between a hit and a track seed [mm]"};
  ParameterRef<unsigned int> m_coneClusteringMaxLayersToTrackSeed{
      this, "ConeClustering:MaxLayersToTrackSeed", config().coneClustering.maxLayersToTrackSeed,
      "layers over which a track seed is used"};
  ParameterRef<unsigned int> m_coneClusteringMaxLayersToTrackLikeHit{
      this, "ConeClustering:MaxLayersToTrackLikeHit",
      config().coneClustering.maxLayersToTrackLikeHit, "layers to look back for a track-like hit"};
  ParameterRef<double> m_coneClusteringTrackPathWidth{this, "ConeClustering:TrackPathWidth",
                                                      config().coneClustering.trackPathWidth,
                                                      "width of the track path [cells]"};
  ParameterRef<double> m_trackClusterAssociationMaxTrackClusterDistance{
      this, "TrackClusterAssociation:MaxTrackClusterDistance",
      config().trackClusterAssociation.maxTrackClusterDistance,
      "largest distance between a track and a cluster [mm]"};
  ParameterRef<unsigned int> m_trackClusterAssociationMaxSearchLayer{
      this, "TrackClusterAssociation:MaxSearchLayer",
      config().trackClusterAssociation.maxSearchLayer,
      "deepest layer in which a cluster is matched to a track"};
  ParameterRef<double> m_trackClusterAssociationParallelDistanceCut{
      this, "TrackClusterAssociation:ParallelDistanceCut",
      config().trackClusterAssociation.parallelDistanceCut,
      "largest distance along the track direction [mm]"};
  ParameterRef<double> m_trackClusterAssociationMinTrackClusterCosAngle{
      this, "TrackClusterAssociation:MinTrackClusterCosAngle",
      config().trackClusterAssociation.minTrackClusterCosAngle,
      "smallest cosine of the angle between track and cluster"};
  ParameterRef<double> m_trackClusterAssociationLowEnergyCut{
      this, "TrackClusterAssociation:LowEnergyCut", config().trackClusterAssociation.lowEnergyCut,
      "clusters below this energy [GeV] go to the track with the closest energy"};
  ParameterRef<double> m_pfoCreationMinClusterHadronicEnergy{
      this, "PfoCreation:MinClusterHadronicEnergy", config().pfoCreation.minClusterHadronicEnergy,
      "smallest energy of a neutral hadron [GeV]"};
  ParameterRef<double> m_pfoCreationMinClusterElectromagneticEnergy{
      this, "PfoCreation:MinClusterElectromagneticEnergy",
      config().pfoCreation.minClusterElectromagneticEnergy, "smallest energy of a photon [GeV]"};
  ParameterRef<unsigned int> m_pfoCreationMinHitsInCluster{
      this, "PfoCreation:MinHitsInCluster", config().pfoCreation.minHitsInCluster,
      "smallest number of hits of a neutral particle"};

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
