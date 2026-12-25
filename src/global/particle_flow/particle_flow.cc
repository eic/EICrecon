// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Derek Anderson, Subhadip Pal

#include <JANA/JApplication.h>
#include <JANA/JApplicationFwd.h>
#include <JANA/Utils/JTypeInfo.h>
#include <edm4eic/Cluster.h>
#include <edm4eic/MCRecoClusterParticleAssociation.h>
#include <edm4eic/MCRecoParticleLinkCollection.h>
#include <edm4eic/ReconstructedParticle.h>
#include <edm4eic/TrackClusterMatch.h>
#include <edm4eic/TrackPoint.h>
#include <edm4eic/TrackSegment.h>
#include <podio/RelationRange.h>
#include <podio/detail/Link.h>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "extensions/jana/JOmniFactoryGeneratorT.h"
#include "factories/calorimetry/CalorimeterClusterRecoCoG_factory.h"
#include "factories/calorimetry/CalorimeterClusterShape_factory.h"
#include "factories/meta/Cloner_factory.h"
#include "factories/meta/CollectionCollector_factory.h"
#include "factories/meta/CopyLinks_factory.h"
#include "factories/meta/FilterMatching_factory.h"
#include "factories/meta/SubDivideCollection_factory.h"
#include "factories/particle_flow/CaloRemnantCombiner_factory.h"
#include "factories/particle_flow/ChargedCandidateMaker_factory.h"
#include "factories/particle_flow/TrackClusterMergeSplitter_factory.h"
#include "factories/particle_flow/TrackClusterSubtractor_factory.h"
#include "factories/particle_flow/TrackProtoClusterMatchPromoter_factory.h"
#include "factories/reco/ClustersToParticles_factory.h"

extern "C" {

void InitPlugin(JApplication* app) {

  using namespace eicrecon;

  InitJANAPlugin(app);

  // ====================================================================
  // EFZero: minimal reference EF
  // ====================================================================

  // --------------------------------------------------------------------
  // EFZ (B) using only reco info
  // --------------------------------------------------------------------

  app->Add(
      new JOmniFactoryGeneratorT<CollectionCollector_factory<edm4eic::TrackClusterMatch, true>>(
          "EcalTrackClusterMatches",
          {"EcalEndcapNTrackClusterMatches", "EcalBarrelTrackClusterMatches",
           "EcalEndcapPTrackClusterMatches"},
          {"EcalTrackClusterMatches"}, app));

  app->Add(
      new JOmniFactoryGeneratorT<FilterMatching_factory<
          edm4eic::Cluster, [](auto* obj) { return obj->getObjectID(); },
          edm4eic::TrackClusterMatch, [](auto* obj) { return obj->getCluster().getObjectID(); }>>(
          "MatchedEcalClusters", {"EcalClusters", "EcalTrackClusterMatches"},
          {"MatchedEcalClusters", "UnmatchedEcalClusters"}, app));

  app->Add(new JOmniFactoryGeneratorT<FilterMatching_factory<
               edm4eic::MCRecoClusterParticleAssociation,
               [](auto* obj) { return obj->getRec().getObjectID(); }, edm4eic::TrackClusterMatch,
               [](auto* obj) { return obj->getCluster().getObjectID(); }>>(
      "MatchedEcalClusterAssociations", {"EcalClusterAssociations", "EcalTrackClusterMatches"},
      {"MatchedEcalClusterAssociations", "UnmatchedEcalClusterAssociations"}, app));

  app->Add(new JOmniFactoryGeneratorT<ClustersToParticles_factory>(
      "ReconstructedNeutralParticlesZero",
      {"UnmatchedEcalClusters", "UnmatchedEcalClusterAssociations"},
      {"ReconstructedNeutralParticlesZero", "ReconstructedNeutralParticleZeroLinks",
       "ReconstructedNeutralParticleZeroAssociations"},
      app));

  app->Add(new JOmniFactoryGeneratorT<
           CollectionCollector_factory<edm4eic::ReconstructedParticle, false>>(
      "ReconstructedParticlesZeroSubset",
      {"ReconstructedChargedParticles", "ReconstructedNeutralParticlesZero"},
      {"ReconstructedParticlesZeroSubset"}, app));

  app->Add(
      new JOmniFactoryGeneratorT<CollectionCollector_factory<edm4eic::MCRecoParticleLink, false>>(
          "ReconstructedParticleZeroLinksSubset",
          {"ReconstructedChargedParticleLinks", "ReconstructedNeutralParticleZeroLinks"},
          {"ReconstructedParticleZeroLinksSubset"}, app));

  app->Add(new JOmniFactoryGeneratorT<Cloner_factory<edm4eic::ReconstructedParticle>>(
      "ReconstructedParticlesZero", {"ReconstructedParticlesZeroSubset"},
      {"ReconstructedParticlesZero"}, app));

  app->Add(new JOmniFactoryGeneratorT<
           CopyLinks_factory<edm4eic::ReconstructedParticle, edm4eic::MCRecoParticleLink>>(
      "ReconstructedParticleZeroLinks",
      {"ReconstructedParticlesZeroSubset", "ReconstructedParticlesZero",
       "ReconstructedParticleZeroLinksSubset"},
      {"ReconstructedParticleZeroLinks"}, app));

  // ====================================================================
  // PFAlpha: baseline PF implementation
  // ====================================================================

  // Per-calorimeter inputs are written once here; collection names are
  // derived from `name` (e.g. <name>Clusters, <name>TrackClusterMatches),
  // so a calorimeter's clusters and track-cluster matches cannot be
  // paired with another calorimeter's by a copy-paste mistake.

  // calorimeters with track-based cluster merging/splitting
  struct SplitMergeCalo {
    std::string name;
    double avgEP;
    double sigEP;
    double drAdd;
    double logWeightBase;
    bool longitudinalShowerInfoAvailable = false;
  };
  const std::vector<SplitMergeCalo> splitMergeCalos{
      // backward
      {.name = "EcalEndcapN", .avgEP = 1.0, .sigEP = 0.10, .drAdd = 0.1, .logWeightBase = 3.6},
      {.name = "HcalEndcapN", .avgEP = 0.60, .sigEP = 0.40, .drAdd = 0.40, .logWeightBase = 6.2},
      // central
      {.name = "HcalBarrel", .avgEP = 0.50, .sigEP = 0.25, .drAdd = 0.40, .logWeightBase = 6.2},
      // forward
      {.name = "EcalEndcapP", .avgEP = 1.0, .sigEP = 0.10, .drAdd = 0.30, .logWeightBase = 3.6},
      {.name                            = "LFHCAL",
       .avgEP                           = 0.50,
       .sigEP                           = 0.25,
       .drAdd                           = 0.30,
       .logWeightBase                   = 4.5,
       .longitudinalShowerInfoAvailable = true},
  };

  // calorimeters with track-based energy subtraction; `projections` is the
  // output of the SubDivideCollection below for hits in `systemID`
  struct SubtractionCalo {
    std::string name;
    std::uint32_t systemID;
    std::string projections;
  };
  const std::vector<SubtractionCalo> subtractionCalos{
      // backward
      {.name        = "EcalEndcapN",
       .systemID    = 103, // EEEMCal
       .projections = "EcalEndcapNCalorimeterTrackProjections"},
      {.name        = "HcalEndcapN",
       .systemID    = 113, // NHCal
       .projections = "HcalEndcapNCalorimeterTrackProjections"},
      // central
      {.name        = "EcalBarrel",
       .systemID    = 101, // BIC
       .projections = "EcalBarrelCalorimeterTrackProjections"},
      {.name        = "HcalBarrel",
       .systemID    = 111, // BHCal
       .projections = "HcalBarrelCalorimeterTrackProjections"},
      // forward
      {.name        = "EcalEndcapP",
       .systemID    = 102, // FEMC
       .projections = "EcalEndcapPCalorimeterTrackProjections"},
      {.name        = "LFHCAL",
       .systemID    = 116, // LFHCAL
       .projections = "LFHCALTrackProjections"},
      {.name        = "HcalEndcapPInsert",
       .systemID    = 115, // FHCal Insert
       .projections = "HcalEndcapPInsertCalorimeterTrackProjections"},
  };

  // --------------------------------------------------------------------
  // PFA (0a) arbitration: merge split clusters
  // --------------------------------------------------------------------

  for (const auto& calo : splitMergeCalos) {
    const auto& name = calo.name;

    app->Add(new JOmniFactoryGeneratorT<TrackClusterMergeSplitter_factory>(
        name + "SplitMergeProtoClusters",
        {name + "TrackClusterMatches", name + "Clusters", "CalorimeterTrackProjections"},
        {name + "SplitMergeProtoClusters", name + "TrackSplitMergeProtoClusterLinks"},
        {.minSigCut                    = -2.0,
         .avgEP                        = calo.avgEP,
         .sigEP                        = calo.sigEP,
         .drAdd                        = calo.drAdd,
         .surfaceToUse                 = 1,
         .transverseEnergyProfileScale = 1.0},
        app // TODO: remove me once fixed
        ));

    app->Add(new JOmniFactoryGeneratorT<CalorimeterClusterRecoCoG_factory>(
        name + "SplitMergeClustersWithoutShapes",
        {name + "SplitMergeProtoClusters", name + "RawHitLinks", name + "RawHitAssociations"},
        {name + "SplitMergeClustersWithoutShapes", name + "SplitMergeClusterLinksWithoutShapes",
         name + "SplitMergeClusterAssociationsWithoutShapes"},
        {.energyWeight    = "log",
         .sampFrac        = 1.0,
         .logWeightBase   = calo.logWeightBase,
         .enableEtaBounds = false},
        app // TODO: Remove me once fixed
        ));

    app->Add(new JOmniFactoryGeneratorT<CalorimeterClusterShape_factory>(
        name + "SplitMergeClusters",
        {name + "SplitMergeClustersWithoutShapes", name + "SplitMergeClusterLinksWithoutShapes"},
        {name + "SplitMergeClusters", name + "SplitMergeClusterLinks",
         name + "SplitMergeClusterAssociations"},
        {.longitudinalShowerInfoAvailable = calo.longitudinalShowerInfoAvailable,
         .energyWeight                    = "log",
         .logWeightBase                   = calo.logWeightBase},
        app));
  }

  // --------------------------------------------------------------------
  // PFA (0b) connection: promote track-protocluster links
  // --------------------------------------------------------------------

  for (const auto& calo : splitMergeCalos) {
    const auto& name = calo.name;

    app->Add(new JOmniFactoryGeneratorT<TrackProtoClusterMatchPromoter_factory>(
        name + "TrackSplitMergeClusterMatches",
        {name + "TrackSplitMergeProtoClusterLinks", name + "SplitMergeProtoClusters",
         name + "SplitMergeClusters"},
        {name + "TrackSplitMergeClusterMatches"}, {}, app));
  }

  // --------------------------------------------------------------------
  // PFA (1a) arbitration: apply track correction to clusters
  // --------------------------------------------------------------------

  std::vector<uint32_t> systemIDs;
  std::vector<std::string> subDividedProjections;
  for (const auto& calo : subtractionCalos) {
    systemIDs.push_back(calo.systemID);
    subDividedProjections.push_back(calo.projections);
  }

  auto subDivideBySystemID =
      [systemIDs](const edm4eic::TrackSegment& projection) -> std::vector<std::size_t> {
    std::vector<std::size_t> indices;
    const auto& points = projection.getPoints();
    for (std::size_t iSysID = 0; iSysID < systemIDs.size(); ++iSysID) {
      for (const auto& point : points) {
        if (point.system == systemIDs[iSysID]) {
          indices.push_back(iSysID);
          break;
        }
      }
    }
    return indices;
  };

  app->Add(new JOmniFactoryGeneratorT<SubDivideCollection_factory<edm4eic::TrackSegment>>(
      "EndcapPBarrelEndcapNCalorimeterTrackProjections", {"CalorimeterTrackProjections"},
      subDividedProjections, {.function = subDivideBySystemID}, app));

  for (const auto& calo : subtractionCalos) {
    const auto& name = calo.name;

    app->Add(new JOmniFactoryGeneratorT<TrackClusterSubtractor_factory>(
        name + "RemnantClusters",
        {name + "TrackClusterMatches", name + "Clusters", calo.projections},
        {name + "RemnantClusters", name + "ExpectedClusters", name + "TrackExpectedClusterLinks",
         name + "TrackExpectedClusterMatches"},
        {.energyFractionToSubtract = 1.0, .defaultPDG = 211, .surfaceToUse = 1},
        app // TODO: remove me once fixed
        ));
  }

  // --------------------------------------------------------------------
  // PFA (1b) arbitration: form charged candidates
  // --------------------------------------------------------------------

  // backward -----------------------------------------------------------

  app->Add(
      new JOmniFactoryGeneratorT<CollectionCollector_factory<edm4eic::TrackClusterMatch, false>>(
          "EndcapNTrackClusterMatches",
          {"EcalEndcapNTrackClusterMatches", "HcalEndcapNTrackClusterMatches"},
          {"EndcapNTrackClusterMatches"}, app));

  app->Add(new JOmniFactoryGeneratorT<ChargedCandidateMaker_factory>(
      "EndcapNChargedCandidateParticlesAlpha", {"EndcapNTrackClusterMatches"},
      {"EndcapNChargedCandidateParticlesAlpha"}, {}, app));

  // central ------------------------------------------------------------

  app->Add(
      new JOmniFactoryGeneratorT<CollectionCollector_factory<edm4eic::TrackClusterMatch, false>>(
          "BarrelTrackClusterMatches",
          {"EcalBarrelTrackClusterMatches", "HcalBarrelTrackClusterMatches"},
          {"BarrelTrackClusterMatches"}, app));

  app->Add(new JOmniFactoryGeneratorT<ChargedCandidateMaker_factory>(
      "BarrelChargedCandidateParticlesAlpha", {"BarrelTrackClusterMatches"},
      {"BarrelChargedCandidateParticlesAlpha"}, {}, app));

  // forward ------------------------------------------------------------

  app->Add(
      new JOmniFactoryGeneratorT<CollectionCollector_factory<edm4eic::TrackClusterMatch, false>>(
          "EndcapPTrackClusterMatches",
          {"EcalEndcapPTrackClusterMatches", "LFHCALTrackClusterMatches",
           "HcalEndcapPInsertTrackClusterMatches"},
          {"EndcapPTrackClusterMatches"}, app));

  app->Add(new JOmniFactoryGeneratorT<ChargedCandidateMaker_factory>(
      "EndcapPChargedCandidateParticlesAlpha", {"EndcapPTrackClusterMatches"},
      {"EndcapPChargedCandidateParticlesAlpha"}, {}, app));

  // --------------------------------------------------------------------
  // PFA (2) arbitration: combine remnants, form neutral candidates
  // --------------------------------------------------------------------

  // backward -----------------------------------------------------------

  app->Add(new JOmniFactoryGeneratorT<CaloRemnantCombiner_factory>(
      "EndcapNNeutralCandidateParticlesAlpha",
      {"EcalEndcapNRemnantClusters", "HcalEndcapNRemnantClusters"},
      {"EndcapNNeutralCandidateParticlesAlpha"}, {.ecalDeltaR = 0.03, .hcalDeltaR = 0.15}, app));

  // central ------------------------------------------------------------

  app->Add(new JOmniFactoryGeneratorT<CaloRemnantCombiner_factory>(
      "BarrelNeutralCandidateParticlesAlpha",
      {"EcalBarrelRemnantClusters", "HcalBarrelRemnantClusters"},
      {"BarrelNeutralCandidateParticlesAlpha"}, {.ecalDeltaR = 0.03, .hcalDeltaR = 0.15}, app));

  // forward ------------------------------------------------------------

  app->Add(new JOmniFactoryGeneratorT<CollectionCollector_factory<edm4eic::Cluster, false>>(
      "CombinedHcalEndcapPRemnantClusters",
      {"LFHCALRemnantClusters", "HcalEndcapPInsertRemnantClusters"},
      {"CombinedHcalEndcapPRemnantClusters"}, app));

  app->Add(new JOmniFactoryGeneratorT<CaloRemnantCombiner_factory>(
      "EndcapPNeutralCandidateParticlesAlpha",
      {"EcalEndcapPRemnantClusters", "CombinedHcalEndcapPRemnantClusters"},
      {"EndcapPNeutralCandidateParticlesAlpha"}, {.ecalDeltaR = 0.03, .hcalDeltaR = 0.15}, app));
}
} // extern "C"
