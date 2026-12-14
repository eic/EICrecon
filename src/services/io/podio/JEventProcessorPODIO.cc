#include "JEventProcessorPODIO.h"

#include <JANA/JApplication.h>
#include <JANA/JApplicationFwd.h>
#include <JANA/JEventSource.h>
#include <JANA/Services/JComponentManager.h>
#include <JANA/Services/JParameterManager.h>
#include <JANA/Utils/JTypeInfo.h>
#include <fmt/format.h>
#include <podio/CollectionBase.h>
#include <podio/Frame.h>
#include <podio/Writer.h>
#include <podio/podioVersion.h>
#if podio_VERSION >= PODIO_VERSION(1, 10, 0)
#include <podio/ROOTWriteOptions.h>
#endif
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <exception>
#include <format>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "extensions/jana/JComponentManager_compat.h"
#include "services/io/podio/JEventSourcePODIO.h"
#include "services/log/Log_service.h"

JEventProcessorPODIO::JEventProcessorPODIO() {
  SetTypeName(NAME_OF_THIS); // Provide JANA with this class's name

  japp->SetDefaultParameter("podio:output_file", m_output_file,
                            "Name of EDM4hep/podio output file to write to. Setting this will "
                            "cause the output file to be created and written to.");

  // Allow user to set PODIO:OUTPUT_FILE to "1" to specify using the default name.
  if (m_output_file == "1") {
    auto* param = japp->GetJParameterManager()->FindParameter("podio:output_file");
    if (param != nullptr) {
      param->SetValue(param->GetDefault());
      m_output_file = param->GetDefault();
    }
  }

  // Get the output directory path for creating a second copy of the output file at the end of processing.
  // (this is duplicating similar functionality in Juggler/Gaudi so assume it is useful).
  japp->SetDefaultParameter("podio:output_file_copy_dir", m_output_file_copy_dir,
                            "Directory name to make an additional copy of the output file to. Copy "
                            "will be done at end of processing. Default is empty string which "
                            "means do not make a copy. No check is made on path existing.");

  // Get the list of output collections to include/exclude
  std::vector<std::string> output_collections = {
      // Header and other metadata
      "EventHeader",

      // Truth record
      "MCParticles",
      "MCBeamElectrons",
      "MCBeamHadrons",
      "MCScatteredElectrons",
      "MCScatteredProtons",
      "MCParticlesHeadOnFrameNoBeamFX",

      // Central tracking hits combined
      "CentralTrackerTruthSeedParameters",
      "CentralTrackerTruthSeeds",
      "B0TrackerTruthSeedParameters",
      "B0TrackerTruthSeeds",
      "CentralCalorimeterRecHits",
      "CentralTrackingRecHits",
      "CentralTrackingRawHitLinks",
      "CentralTrackingCalorimeterRecHits",
      "CentralTrackingRawHitAssociations",
      "CentralTrackSeeds",
      "CentralTrackSeedParameters",
      "CentralTrackerMeasurements",
      "CentralWithoutTOFTrackerMeasurements",

      // Si tracker hits
      "SiBarrelTrackerRecHits",
      "SiBarrelVertexRecHits",
      "SiEndcapTrackerRecHits",

      "SiBarrelRawHits",
      "SiBarrelVertexRawHits",
      "SiEndcapTrackerRawHits",

      "SiBarrelVertexNoiseRawHits",
      "SiBarrelNoiseRawHits",
      "SiEndcapTrackerNoiseRawHits",

      "SiBarrelVertexRawHitsWithNoise",
      "SiBarrelRawHitsWithNoise",
      "SiEndcapTrackerRawHitsWithNoise",

      "SiBarrelHits",
      "VertexBarrelHits",
      "TrackerEndcapHits",

      "SiBarrelRawHitLinks",
      "SiBarrelRawHitAssociations",
      "SiBarrelVertexRawHitLinks",
      "SiBarrelVertexRawHitAssociations",
      "SiEndcapTrackerRawHitLinks",
      "SiEndcapTrackerRawHitAssociations",

      // TOF
      "TOFBarrelHits",
      "TOFBarrelSharedHits",
      "TOFBarrelSharedRawHits",
      "TOFBarrelSharedRecHits",
      "TOFBarrelSharedRawHitLinks",
      "TOFBarrelSharedRawHitAssociations",
      "TOFBarrelClusterHits",
      "TOFEndcapHits",
      "TOFEndcapSharedHits",
      "TOFEndcapSharedRawHits",
      "TOFEndcapSharedRecHits",
      "TOFEndcapSharedRawHitLinks",
      "TOFEndcapSharedRawHitAssociations",
      "TOFEndcapClusterHits",
      "TOFBarrelADCTDC",
      "TOFEndcapADCTDC",

      "CombinedTOFTruthSeededParticleIDs",
      "CombinedTOFParticleIDs",

      // DRICH
      "DRICHRawHits",
      "DRICHRawHitsLinks",
      "DRICHRawHitsAssociations",
      "DRICHAerogelTracks",
      "DRICHGasTracks",
      "DRICHAerogelIrtCherenkovParticleID",
      "DRICHGasIrtCherenkovParticleID",
      "DRICHTruthSeededParticleIDs",
      "DRICHParticleIDs",
      "DRICHTracks",
      "DRICHIrtRadiatorInfo",
      "DRICHIrtParticles",

      // PFRICH
      "RICHEndcapNTruthSeededParticleIDs",
      "RICHEndcapNParticleIDs",
      "PFRICHTracks",
      "PFRICHIrtRadiatorInfo",
      "PFRICHIrtParticles",

      // MPGD
      "MPGDBarrelRecHits",
      "OuterMPGDBarrelRecHits",
      "BackwardMPGDEndcapRecHits",
      "ForwardMPGDEndcapRecHits",

      "MPGDBarrelRawHits",
      "OuterMPGDBarrelRawHits",
      "BackwardMPGDEndcapRawHits",
      "ForwardMPGDEndcapRawHits",

      "MPGDBarrelHits",
      "OuterMPGDBarrelHits",
      "BackwardMPGDEndcapHits",
      "ForwardMPGDEndcapHits",

      "MPGDBarrelRawHitLinks",
      "MPGDBarrelRawHitAssociations",
      "OuterMPGDBarrelRawHitLinks",
      "OuterMPGDBarrelRawHitAssociations",
      "BackwardMPGDEndcapRawHitLinks",
      "BackwardMPGDEndcapRawHitAssociations",
      "ForwardMPGDEndcapRawHitLinks",
      "ForwardMPGDEndcapRawHitAssociations",

      // LOWQ2 hits
      "TaggerTrackerHits",
      "TaggerTrackerSharedHits",
      "TaggerTrackerHitPulses",
      "TaggerTrackerCombinedPulses",
      "TaggerTrackerCombinedPulsesWithNoise",
      "TaggerTrackerRawHits",
      "TaggerTrackerRawHitLinks",
      "TaggerTrackerRawHitAssociations",
      "TaggerTrackerM1L0ClusterPositions",
      "TaggerTrackerM1L1ClusterPositions",
      "TaggerTrackerM1L2ClusterPositions",
      "TaggerTrackerM1L3ClusterPositions",
      "TaggerTrackerM2L0ClusterPositions",
      "TaggerTrackerM2L1ClusterPositions",
      "TaggerTrackerM2L2ClusterPositions",
      "TaggerTrackerM2L3ClusterPositions",
      "TaggerTrackerM1LocalTracks",
      "TaggerTrackerM2LocalTracks",
      "TaggerTrackerM1LocalTrackLinks",
      "TaggerTrackerM1LocalTrackAssociations",
      "TaggerTrackerM2LocalTrackLinks",
      "TaggerTrackerM2LocalTrackAssociations",
      "TaggerTrackerLocalTracks",
      "TaggerTrackerLocalTrackLinks",
      "TaggerTrackerLocalTrackAssociations",
      "TaggerTrackerReconstructedParticles",
      "TaggerTrackerReconstructedParticleLinks",
      "TaggerTrackerReconstructedParticleAssociations",

      // Forward & Far forward hits
      "B0TrackerTruthSeeds",
      "B0TrackerRecHits",
      "B0TrackerRawHits",
      "B0TrackerHits",
      "B0TrackerRawHitLinks",
      "B0TrackerRawHitAssociations",
      "B0TrackerSeeds",
      "B0TrackerSeedParameters",
      "B0TrackerMeasurements",

      "ForwardRomanPotRecHits",
      "ForwardOffMTrackerRecHits",

      "ForwardRomanPotRecParticles",
      "ForwardRomanPotRecLabFrameParticles",
      "ForwardRomanPotStaticRecParticles",
      "ForwardOffMRecParticles",
      "ForwardOffMRecLabFrameParticles",

      "ForwardRomanPotHits",
      "ForwardRomanPotRawHits",
      "ForwardRomanPotRawHitLinks",
      "ForwardRomanPotRawHitAssociations",
      "ForwardOffMTrackerHits",
      "ForwardOffMTrackerRawHits",
      "ForwardOffMTrackerRawHitLinks",
      "ForwardOffMTrackerRawHitAssociations",

      // Reconstructed data
      "GeneratedParticles",
      "GeneratedBreitFrameParticles",
      "ReconstructedParticles",
      "ReconstructedParticleLinks",
      "ReconstructedParticleAssociations",
      "ReconstructedTruthSeededChargedParticles",
      "ReconstructedTruthSeededChargedParticleLinks",
      "ReconstructedTruthSeededChargedParticleAssociations",
      "ReconstructedChargedRealPIDParticles",
      "ReconstructedChargedRealPIDParticleIDs",
      "ReconstructedChargedParticles",
      "ReconstructedChargedParticleLinks",
      "ReconstructedChargedParticleAssociations", // Used by associations below
      "MCScatteredElectronLinks",                 // Remove if/when used internally
      "MCScatteredElectronAssociations",          // Remove if/when used internally
      "MCNonScatteredElectronLinks",              // Remove if/when used internally
      "MCNonScatteredElectronAssociations",       // Remove if/when used internally
      "ReconstructedBreitFrameParticles",

      // Truthiness (reconstructed <-> truth comparisons)
      "Truthiness",

      "ReconstructedNeutralParticles",
      "ReconstructedNeutralParticleLinks",
      "ReconstructedNeutralParticleAssociations",
      "ReconstructedNeutralJets",

      // Central tracking
      "CentralTrackSegments",
      "CentralTrackVertices",
      "CentralCKFTruthSeededTrajectories",
      "CentralCKFTruthSeededTracks",
      "CentralCKFTruthSeededTrackLinks",
      "CentralCKFTruthSeededTrackAssociations",
      "CentralCKFTruthSeededTrackParameters",
      "CentralCKFTrajectories",
      "CentralCKFTracks",
      "CentralCKFTrackLinks",
      "CentralCKFTrackAssociations",
      "CentralCKFTrackParameters",
      // tracking properties - true seeding
      "CentralCKFTruthSeededTrajectoriesUnfiltered",
      "CentralCKFTruthSeededTracksUnfiltered",
      "CentralCKFTruthSeededTrackUnfilteredLinks",
      "CentralCKFTruthSeededTrackUnfilteredAssociations",
      "CentralCKFTruthSeededTrackParametersUnfiltered",
      // tracking properties - true seeding, with time
      "CentralCKFTruthSeededTimeTrajectoriesUnfiltered",
      "CentralCKFTruthSeededTimeTracksUnfiltered",
      "CentralCKFTruthSeededTimeTrackUnfilteredLinks",
      "CentralCKFTruthSeededTimeTrackUnfilteredAssociations",
      "CentralCKFTruthSeededTimeTrackParametersUnfiltered",
      "CentralCKFTruthSeededTimeTrajectories",
      "CentralCKFTruthSeededTimeTracks",
      "CentralCKFTruthSeededTimeTrackLinks",
      "CentralCKFTruthSeededTimeTrackAssociations",
      "CentralCKFTruthSeededTimeTrackParameters",
      // tracking properties - realistic seeding
      "CentralCKFTrajectoriesUnfiltered",
      "CentralCKFTracksUnfiltered",
      "CentralCKFTrackUnfilteredLinks",
      "CentralCKFTrackUnfilteredAssociations",
      "CentralCKFTrackParametersUnfiltered",
      // tracking properties - realistic seeding, with time
      "CentralCKFTimeTrajectoriesUnfiltered",
      "CentralCKFTimeTracksUnfiltered",
      "CentralCKFTimeTrackUnfilteredLinks",
      "CentralCKFTimeTrackUnfilteredAssociations",
      "CentralCKFTimeTrackParametersUnfiltered",
      "CentralCKFTimeTrajectories",
      "CentralCKFTimeTracks",
      "CentralCKFTimeTrackLinks",
      "CentralCKFTimeTrackAssociations",
      "CentralCKFTimeTrackParameters",

      // B0 tracking
      "B0TrackerCKFTruthSeededTrajectories",
      "B0TrackerCKFTruthSeededTracks",
      "B0TrackerCKFTruthSeededTrackLinks",
      "B0TrackerCKFTruthSeededTrackAssociations",
      "B0TrackerCKFTruthSeededTrackParameters",
      "B0TrackerCKFTrajectories",
      "B0TrackerCKFTracks",
      "B0TrackerCKFTrackLinks",
      "B0TrackerCKFTrackAssociations",
      "B0TrackerCKFTrackParameters",
      // tracking properties - true seeding
      "B0TrackerCKFTruthSeededTrajectoriesUnfiltered",
      "B0TrackerCKFTruthSeededTracksUnfiltered",
      "B0TrackerCKFTruthSeededTrackUnfilteredLinks",
      "B0TrackerCKFTruthSeededTrackUnfilteredAssociations",
      "B0TrackerCKFTruthSeededTrackParametersUnfiltered",
      // tracking properties - realistic seeding
      "B0TrackerCKFTrajectoriesUnfiltered",
      "B0TrackerCKFTrackParametersUnfiltered",
      "B0TrackerCKFTracksUnfiltered",
      "B0TrackerCKFTrackUnfilteredLinks",
      "B0TrackerCKFTrackUnfilteredAssociations",

      "CentralAndB0TrackVertices",

      // Inclusive kinematics
      "InclusiveKinematicsDA",
      "InclusiveKinematicsJB",
      "InclusiveKinematicsML",
      "InclusiveKinematicsSigma",
      "InclusiveKinematicseSigma", // Deprecated, use ESigma
      "InclusiveKinematicsESigma",
      "InclusiveKinematicsElectron",
      "InclusiveKinematicsTruth", // Deprecated, use TruthBare
      "InclusiveKinematicsTruthBare",
      "GeneratedJets",
      "GeneratedChargedJets",
      "GeneratedCentauroJets",
      "ReconstructedJets",
      "ReconstructedChargedJets",
      "ReconstructedCentauroJets",
      "ReconstructedElectrons",
      "ScatteredElectronsTruth",
      "ScatteredElectronsEMinusPz",
      "ScatteredElectronsEMinusPzByPt",
      "PrimaryVertices",
      "SecondaryVerticesHelix",
      "PrimaryVerticesAMVF",
      "SecondaryVerticesAMVF",
      "HadronicFinalState",

      // Track projections
      "CalorimeterTrackProjections",

      // Ecal stuff
      "EcalEndcapNRawHits",
      "EcalEndcapNRecHits",
      "EcalEndcapNTruthClusters",
      "EcalEndcapNTruthClusterLinks",
      "EcalEndcapNTruthClusterAssociations",
      "EcalEndcapNClusters",
      "EcalEndcapNClusterLinks",
      "EcalEndcapNClusterAssociations",
      "EcalEndcapPRawHits",
      "EcalEndcapPRecHits",
      "EcalEndcapPTruthClusters",
      "EcalEndcapPTruthClusterLinks",
      "EcalEndcapPTruthClusterAssociations",
      "EcalEndcapPClusters",
      "EcalEndcapPClusterLinks",
      "EcalEndcapPClusterAssociations",
      "EcalBarrelClusters",
      "EcalBarrelClusterLinks",
      "EcalBarrelClusterAssociations",
      "EcalBarrelTruthClusters",
      "EcalBarrelTruthClusterLinks",
      "EcalBarrelTruthClusterAssociations",
      "EcalBarrelImagingProcessedHits",
      "EcalBarrelImagingProcessedHitContributions",
      "EcalBarrelImagingRawHits",
      "EcalBarrelImagingRawHitLinks",
      "EcalBarrelImagingRawHitAssociations",
      "EcalBarrelImagingRecHits",
      "EcalBarrelImaging1stLayerRecHits",
      "EcalBarrelImagingTrackerRecHits",
      "EcalBarrelImagingClusters",
      "EcalBarrelImagingClusterLinks",
      "EcalBarrelImagingClusterAssociations",
      "EcalBarrelScFiPAttenuatedHits",
      "EcalBarrelScFiPAttenuatedHitContributions",
      "EcalBarrelScFiNAttenuatedHits",
      "EcalBarrelScFiNAttenuatedHitContributions",
      "EcalBarrelScFiPNpeHits",
      "EcalBarrelScFiNNpeHits",
      "EcalBarrelScFiRawHits",
      "EcalBarrelScFiPCALOROCHits",
      "EcalBarrelScFiNCALOROCHits",
      "EcalBarrelScFiRecHits",
      "EcalBarrelScFiClusters",
      "EcalBarrelScFiClusterLinks",
      "EcalBarrelScFiClusterAssociations",
      "EcalBarrelScFiTopoClusters",
      "EcalBarrelScFiTopoClusterLinks",
      "EcalBarrelScFiTopoClusterAssociations",
      "EcalLumiSpecRawHits",
      "EcalLumiSpecRecHits",
      "EcalLumiSpecTruthClusters",
      "EcalLumiSpecTruthClusterLinks",
      "EcalLumiSpecTruthClusterAssociations",
      "EcalLumiSpecClusters",
      "EcalLumiSpecClusterLinks",
      "EcalLumiSpecClusterAssociations",
      "HcalEndcapNRawHits",
      "HcalEndcapNRecHits",
      "HcalEndcapNMergedHits",
      "HcalEndcapNClusters",
      "HcalEndcapNClusterLinks",
      "HcalEndcapNClusterAssociations",
      "HcalEndcapPInsertRawHits",
      "HcalEndcapPInsertRecHits",
      "HcalEndcapPInsertMergedHits",
      "HcalEndcapPInsertClusters",
      "HcalEndcapPInsertClusterLinks",
      "HcalEndcapPInsertClusterAssociations",
      "LFHCALRawHits",
      "LFHCALRecHits",
      "LFHCALClusters",
      "LFHCALClusterLinks",
      "LFHCALClusterAssociations",
      "HcalBarrelRawHits",
      "HcalBarrelRecHits",
      "HcalBarrelMergedHits",
      "HcalBarrelClusters",
      "HcalBarrelClusterLinks",
      "HcalBarrelClusterAssociations",
      "B0ECalRawHits",
      "B0ECalRecHits",
      "B0ECalClusters",
      "B0ECalClusterLinks",
      "B0ECalClusterAssociations",
      "HcalEndcapNTruthClusters",
      "HcalEndcapNTruthClusterLinks",
      "HcalEndcapNTruthClusterAssociations",
      "HcalBarrelTruthClusters",
      "HcalBarrelTruthClusterLinks",
      "HcalBarrelTruthClusterAssociations",

      //ZDC Ecal
      "EcalFarForwardZDCRawHits",
      "EcalFarForwardZDCRecHits",
      "EcalFarForwardZDCClusters",
      "EcalFarForwardZDCClusterLinks",
      "EcalFarForwardZDCClusterAssociations",
      "EcalFarForwardZDCTruthClusters",
      "EcalFarForwardZDCTruthClusterLinks",
      "EcalFarForwardZDCTruthClusterAssociations",

      //ZDC HCal
      "HcalFarForwardZDCRawHits",
      "HcalFarForwardZDCRecHits",
      "HcalFarForwardZDCSubcellHits",
      "HcalFarForwardZDCClusters",
      "HcalFarForwardZDCClusterLinks",
      "HcalFarForwardZDCClusterAssociations",
      "HcalFarForwardZDCClustersBaseline",
      "HcalFarForwardZDCClusterLinksBaseline",
      "HcalFarForwardZDCClusterAssociationsBaseline",
      "HcalFarForwardZDCTruthClusters",
      "HcalFarForwardZDCTruthClusterLinks",
      "HcalFarForwardZDCTruthClusterAssociations",
      "ReconstructedHcalFarForwardZDCNeutrals",
      "ReconstructedB0EcalNeutrals",
      "ReconstructedEcalEndcapPNeutrals",
      "ReconstructedLFHCALNeutrals",
      "ReconstructedLambdaCandidates",
      "ReconstructedLambdaCandidateDecayProductsCM",
      "ReconstructedChargedLambdas",
      "ReconstructedTruthSeededChargedLambdas",

      // DIRC
      "DIRCRawHits",
      "DIRCTruthSeededParticleIDs",
      "DIRCParticleIDs",

      "EcalEndcapPTrackClusterMatches",
      "LFHCALTrackClusterMatches",
      "HcalEndcapPInsertTrackClusterMatches",
      "EcalBarrelTrackClusterMatches",
      "HcalBarrelTrackClusterMatches",
      "EcalEndcapNTrackClusterMatches",
      "HcalEndcapNTrackClusterMatches",

      // energy flow
      "ReconstructedNeutralParticlesZero",
      "ReconstructedNeutralParticleZeroLinks",
      "ReconstructedParticlesZero",
      "ReconstructedParticleZeroLinks",

      // particle flow
      "EcalEndcapNSplitMergeClusters",
      "EcalEndcapNSplitMergeClusterLinks",
      "EcalEndcapNSplitMergeClusterAssociations",
      "EcalEndcapNTrackSplitMergeClusterMatches",
      "EcalEndcapNRemnantClusters",
      "EcalEndcapNExpectedClusters",
      "EcalEndcapNTrackExpectedClusterLinks",
      "EcalEndcapNTrackExpectedClusterMatches",
      "HcalEndcapNSplitMergeClusters",
      "HcalEndcapNSplitMergeClusterLinks",
      "HcalEndcapNSplitMergeClusterAssociations",
      "HcalEndcapNRemnantClusters",
      "HcalEndcapNExpectedClusters",
      "HcalEndcapNTrackExpectedClusterLinks",
      "HcalEndcapNTrackExpectedClusterMatches",
      "HcalEndcapNTrackSplitMergeClusterMatches",
      "EcalBarrelRemnantClusters",
      "EcalBarrelExpectedClusters",
      "EcalBarrelTrackExpectedClusterLinks",
      "EcalBarrelTrackExpectedClusterMatches",
      "HcalBarrelSplitMergeClusters",
      "HcalBarrelSplitMergeClusterLinks",
      "HcalBarrelSplitMergeClusterAssociations",
      "HcalBarrelRemnantClusters",
      "HcalBarrelExpectedClusters",
      "HcalBarrelTrackExpectedClusterLinks",
      "HcalBarrelTrackExpectedClusterMatches",
      "HcalBarrelTrackSplitMergeClusterMatches",
      "EcalEndcapPSplitMergeClusters",
      "EcalEndcapPSplitMergeClusterLinks",
      "EcalEndcapPSplitMergeClusterAssociations",
      "EcalEndcapPTrackSplitMergeClusterMatches",
      "EcalEndcapPRemnantClusters",
      "EcalEndcapPExpectedClusters",
      "EcalEndcapPTrackExpectedClusterLinks",
      "EcalEndcapPTrackExpectedClusterMatches",
      "LFHCALSplitMergeClusters",
      "LFHCALSplitMergeClusterLinks",
      "LFHCALSplitMergeClusterAssociations",
      "LFHCALTrackSplitMergeClusterMatches",
      "LFHCALRemnantClusters",
      "LFHCALExpectedClusters",
      "LFHCALTrackExpectedClusterLinks",
      "LFHCALTrackExpectedClusterMatches",
      "HcalEndcapPInsertRemnantClusters",
      "HcalEndcapPInsertExpectedClusters",
      "HcalEndcapPInsertTrackExpectedClusterLinks",
      "HcalEndcapPInsertTrackExpectedClusterMatches",
      "EndcapNChargedCandidateParticlesAlpha",
      "EndcapNNeutralCandidateParticlesAlpha",
      "BarrelChargedCandidateParticlesAlpha",
      "BarrelNeutralCandidateParticlesAlpha",
      "EndcapPChargedCandidateParticlesAlpha",
      "EndcapPNeutralCandidateParticlesAlpha",
  };
  std::vector<std::string> output_include_collections; // appended to output_collections
  std::vector<std::string> output_exclude_collections; // need to get as vector, then convert to set
  japp->SetDefaultParameter(
      "podio:output_collections", output_collections,
      "Comma separated list of collection names to write out. If not set, all collections will be "
      "written (including ones from input file). Don't set this and use "
      "PODIO:OUTPUT_EXCLUDE_COLLECTIONS to write everything except a selection.");
  japp->SetDefaultParameter(
      "podio:output_include_collections", output_include_collections,
      "Comma separated list of collection names to append to the default output_collections "
      "list. Use this to add collections without having to re-specify the whole default list.");
  japp->SetDefaultParameter("podio:output_exclude_collections", output_exclude_collections,
                            "Comma separated list of collection names to not write out.");
  japp->SetDefaultParameter(
      "podio:print_collections", m_collections_to_print,
      "Comma separated list of collection names to print to screen, e.g. for debugging.");
  japp->SetDefaultParameter(
      "podio:output_backend", m_output_backend,
      "Output backend: 'root' for TTree (default) or 'rntuple' for RNTuple format");
  japp->SetDefaultParameter(
      "podio:output_compression_algorithm", m_output_compression_algorithm,
      "Compression algorithm for 'root' and 'rntuple' output backends: 'zlib', 'lzma', 'lz4', "
      "'zstd' or 'none'. Empty (default) keeps the podio writer default.");
  japp->SetDefaultParameter(
      "podio:output_compression_level", m_output_compression_level,
      "Compression level (1-9) for podio:output_compression_algorithm. Negative (default) uses "
      "the ROOT default level for the chosen algorithm.");

  output_collections.insert(output_collections.end(), output_include_collections.begin(),
                            output_include_collections.end());
  m_output_collections =
      std::set<std::string>(output_collections.begin(), output_collections.end());
  m_output_exclude_collections =
      std::set<std::string>(output_exclude_collections.begin(), output_exclude_collections.end());
}

void JEventProcessorPODIO::Init() {

  auto* app = GetApplication();
  m_log     = app->GetService<Log_service>()->logger("JEventProcessorPODIO");

  // Convert backend selection to lowercase for case-insensitive comparison
  std::string backend_lower = m_output_backend;
  std::transform(backend_lower.begin(), backend_lower.end(), backend_lower.begin(),
                 [](unsigned char c) { return std::tolower(c); });

  m_log->info("Using '{}' backend for output file: {}", backend_lower, m_output_file);

  try {
    m_writer = std::make_unique<podio::Writer>(MakeWriter(m_output_file));
  } catch (const std::exception& e) {
    throw std::runtime_error(
        std::format("Failed to create writer with backend '{}': {}", backend_lower, e.what()));
  }
}

podio::Writer JEventProcessorPODIO::MakeWriter(const std::string& output_file) const {
  std::string backend_lower = m_output_backend;
  std::ranges::transform(backend_lower, backend_lower.begin(),
                         [](unsigned char c) { return std::tolower(c); });
  std::string algorithm_lower = m_output_compression_algorithm;
  std::ranges::transform(algorithm_lower, algorithm_lower.begin(),
                         [](unsigned char c) { return std::tolower(c); });

  if (algorithm_lower.empty()) {
    if (m_output_compression_level >= 0) {
      throw std::invalid_argument("podio:output_compression_level requires "
                                  "podio:output_compression_algorithm to be set");
    }
    return podio::makeWriter(output_file, backend_lower);
  }

  // Values of ROOT::RCompressionSetting::EAlgorithm and the matching default levels from
  // ROOT::RCompressionSetting::EDefaults
  struct AlgorithmInfo {
    int code;
    int default_level;
  };
  static const std::map<std::string, AlgorithmInfo> algorithms{
      {"none", {.code = 0, .default_level = 0}}, {"zlib", {.code = 1, .default_level = 1}},
      {"lzma", {.code = 2, .default_level = 7}}, {"lz4", {.code = 4, .default_level = 4}},
      {"zstd", {.code = 5, .default_level = 5}},
  };
  auto it = algorithms.find(algorithm_lower);
  if (it == algorithms.end()) {
    throw std::invalid_argument(std::format(
        "Unknown podio:output_compression_algorithm '{}', expected one of: zlib, lzma, lz4, "
        "zstd, none",
        m_output_compression_algorithm));
  }
  if (m_output_compression_level > 9) {
    throw std::invalid_argument(std::format(
        "Invalid podio:output_compression_level {}, expected 1-9", m_output_compression_level));
  }
  const auto [code, default_level] = it->second;
  int level = (m_output_compression_level < 0) ? default_level : m_output_compression_level;
  // A level of 0 disables compression in ROOT regardless of the algorithm
  int compression_settings = (code == 0 || level == 0) ? 0 : code * 100 + level;

  m_log->info("Using compression algorithm '{}' with level {} (ROOT compression setting {})",
              algorithm_lower, level, compression_settings);

#if podio_VERSION >= PODIO_VERSION(1, 10, 0)
  return podio::WriterFor{output_file}
      .withType(backend_lower)
      .withOptions(podio::ROOTWriteOptions{.compressionSettings = compression_settings})
      .create();
#else
  throw std::runtime_error("Setting podio:output_compression_algorithm requires podio >= 1.10");
#endif
}

void JEventProcessorPODIO::FindCollectionsToWrite(const std::shared_ptr<const JEvent>& event) {

  // Set up the set of collections_to_write.
  std::vector<std::string> all_collections = event->GetAllCollectionNames();

  if (m_output_collections.empty()) {
    // User has not specified an include list, so we include _all_ PODIO collections present in the first event.
    for (const std::string& col : all_collections) {
      if (m_output_exclude_collections.find(col) == m_output_exclude_collections.end()) {
        m_collections_to_write.push_back(col);
        m_log->debug("Persisting collection '{}'", col);
      }
    }
  } else {
    m_log->debug("Persisting podio types from includes list");

    // We match up the include list with what is actually present in the event
    std::set<std::string> all_collections_set(all_collections.begin(), all_collections.end());
    auto [matched, unmatched_patterns] =
        MatchCollections(all_collections_set, m_output_collections, m_output_exclude_collections);

    for (const auto& entry : unmatched_patterns) {
      m_log->warn("Explicitly included collection '{}' not present in factory set, omitting.",
                  entry);
    }
    for (const auto& col : matched) {
      m_collections_to_write.push_back(col);
      m_log->debug("Persisting collection '{}'", col);
    }
  }
}

void JEventProcessorPODIO::Process(const std::shared_ptr<const JEvent>& event) {

  // Find all collections to write from the first event
  std::call_once(m_is_first_event, &JEventProcessorPODIO::FindCollectionsToWrite, this, event);

  // Print the contents of some collections, just for debugging purposes
  // Do this before writing just in case writing crashes
  if (!m_collections_to_print.empty()) {
    m_log->info("========================================");
    m_log->info("JEventProcessorPODIO: Event {}", event->GetEventNumber());
    ;
  }
  for (const auto& coll_name : m_collections_to_print) {
    m_log->info("------------------------------");
    m_log->info("{}", coll_name);
    try {
      const auto* coll_ptr = event->GetCollectionBase(coll_name);
      if (coll_ptr == nullptr) {
        m_log->info("missing");
      } else {
        std::stringstream ss;
        coll_ptr->print(ss);
        m_log->info(ss.str());
      }
    } catch (std::exception& e) {
      m_log->info("missing");
    }
  }

  m_log->trace("==================================");
  m_log->trace("Event #{}", event->GetEventNumber());

  // Make sure that all factories get called that need to be written into the frame.
  // We need to do this for _all_ factories unless we've constrained it by using includes/excludes.
  // Note that all collections need to be present in the first event, as podio::RootFrameWriter constrains us to write one event at a time, so there
  // is no way to add a new branch after the first event.

  // If we get an exception below while trying to add a factory for any
  // reason then mark that factory as bad and don't try running it again.
  // This is motivated by trying to write EcalBarrelSciGlass objects for
  // data simulated using the imaging calorimeter. In that case, it will
  // always throw an exception, but DD4hep also prints its own error message.
  // Thus, to prevent that error message every event, we must avoid calling
  // it.

  // Activate factories.
  // (iterate over a copy, since the list may be pruned concurrently after the first event)
  std::vector<std::string> collections_to_activate;
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    collections_to_activate = m_collections_to_write;
  }
  std::vector<std::string> successful_collections;
  std::set<std::string> failed_collections;
  for (const std::string& coll : collections_to_activate) {
    try {
      m_log->trace("Ensuring factory for collection '{}' has been called.", coll);
      const auto* coll_ptr = event->GetCollectionBase(coll);
      if (coll_ptr == nullptr) {
        // If a collection is missing from the frame, the podio root writer will segfault.
        // To avoid this, we treat this as a failing collection and omit from this point onwards.
        // However, this code path is expected to be unreachable because any missing collection will be
        // replaced with an empty collection in JFactoryPodioTFixed::Create.
        if (!failed_collections.contains(coll)) {
          m_log->error("Omitting PODIO collection '{}' because it is null", coll);
          failed_collections.insert(coll);
        }
      } else {
        m_log->trace("Including PODIO collection '{}'", coll);
        successful_collections.push_back(coll);
      }
    } catch (std::exception& e) {
      // Limit printing warning to just once per factory
      if (!failed_collections.contains(coll)) {
        m_log->error("Omitting PODIO collection '{}' due to exception: {}.", coll, e.what());
        failed_collections.insert(coll);
      }
    }
  }

  // Frame will contain data from all Podio factories that have been triggered,
  // including by the `event->GetCollectionBase(coll);` above.
  // Note that collections MUST be present in frame. If a collection is null, the writer will segfault.
  const auto* frame = event->GetSingle<podio::Frame>();
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    // Collections that are not in the frame at all (as opposed to empty) cannot be written.
    // This happens when a factory can never run for this input, e.g. truth associations of a
    // digitization factory whose raw hits are read from a digitization-only input file. Since
    // the set of written collections is fixed by the first written event, omit them here.
    if (!m_collections_to_write_pruned) {
      std::erase_if(m_collections_to_write, [this, frame](const std::string& coll) {
        if (frame->get(coll) == nullptr) {
          m_log->warn("Omitting PODIO collection '{}' from output since it is not in the frame",
                      coll);
          return true;
        }
        return false;
      });
      m_collections_to_write_pruned = true;
    }
    m_writer->writeFrame(*frame, "events", m_collections_to_write);
  }
}

void JEventProcessorPODIO::PropagateNonEventCategories() {
  // Propagate all non-event frames from input to output
  auto* app                 = GetApplication();
  auto component_manager    = app->GetService<JComponentManager>();
  const auto& event_sources = eicrecon::jana_compat::GetEventSources(component_manager);
  for (auto* source : event_sources) {
    auto* podio_source = dynamic_cast<JEventSourcePODIO*>(source);
    if (podio_source == nullptr)
      continue;
    for (const auto& _category : podio_source->getAvailableCategories()) {
      std::string category{_category};
      if (category == "events")
        continue;
      std::size_t n = podio_source->getEntries(category);
      for (std::size_t i = 0; i < n; ++i) {
        m_writer->writeFrame(podio_source->getFrame(category, i), category);
      }
      m_log->info("Propagated {} '{}' frame(s) to output file", n, category);
    }
  }
}

void JEventProcessorPODIO::Finish() {
  PropagateNonEventCategories();
  m_writer->finish();
}
