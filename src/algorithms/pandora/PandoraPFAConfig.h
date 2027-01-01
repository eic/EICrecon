// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#pragma once

#include <string>
#include <vector>

namespace eicrecon {

/// How the hits of one calorimeter hit collection are presented to Pandora.
struct PandoraCaloHitConfig {
  /// Reconstructed energy deposited in one cell by a minimum ionizing particle [GeV].
  double mipEnergy{1.0};

  /// Factor applied to the hit energy before it is counted as cluster energy. Use 0 for
  /// collections which only provide positions, so that energy is not counted twice.
  double energyScale{1.0};

  /// Transverse cell size [mm], which sets the scale of the distance cuts in the clustering.
  /// Use 0 to take the size from the hit dimensions.
  double cellSize{0.0};

  /// Material in one cell, along its depth, in radiation and nuclear interaction lengths.
  double radiationLengths{1.0};
  double interactionLengths{0.0};
};

/// The part of the detector covered by a calorimeter.
enum class PandoraCaloRegion {
  BARREL,          ///< layers are stacked along the transverse distance to the beam axis
  BACKWARD_ENDCAP, ///< layers are stacked along -z
  FORWARD_ENDCAP   ///< layers are stacked along +z
};

/// Position and layering of one calorimeter. All positions are DD4hep expressions, for example
/// "EcalBarrel_rmin" or "20*mm".
struct PandoraCalorimeterConfig {
  std::string id; ///< constant with the DD4hep system ID
  PandoraCaloRegion region{PandoraCaloRegion::BARREL};
  std::string front;          ///< distance to the front face: radius (barrel) or |z| (endcap)
  std::string acceptanceMin;  ///< lower edge of the front face: signed z (barrel) or r (endcap)
  std::string acceptanceMax;  ///< upper edge of the front face: signed z (barrel) or r (endcap)
  std::string layerThickness; ///< depth of one pseudo-layer
  unsigned int nLayers{1};    ///< number of pseudo-layers; deeper hits are put in the last one
};

/// Values for the Pandora settings. Each structure is one section of the settings XML file, an
/// algorithm type or a plugin, and each member is the parameter with the same name. The values are
/// set in all sections of this name which the settings file has; the file defines which algorithms
/// run, and the parameters which are not listed here.
///
/// Lengths are in mm and energies in GeV. "Fine" parameters apply to the electromagnetic and
/// "Coarse" parameters to the hadronic calorimeters; "PadWidths" are in units of the cell size.

/// Identification of electromagnetic showers, which are photons if they have no track.
struct PandoraEmShowerIdConfig {
  double maxHadronicFraction{0.15}; ///< largest fraction of the energy in hadronic calorimeters
};

/// Identification of electrons: an electromagnetic shower with one track.
struct PandoraElectronIdConfig {
  double maxHadronicFraction{0.15}; ///< largest fraction of the energy in hadronic calorimeters
  double minEnergyOverMomentum{0.75};
  double maxEnergyOverMomentum{1.25};
};

/// Cone clustering, in all calorimeters together.
struct PandoraConeClusteringConfig {
  unsigned int layersToStepBackFine{3};
  unsigned int layersToStepBackCoarse{3};
  double sameLayerPadWidthsFine{2.5};
  double sameLayerPadWidthsCoarse{2.5};
  /// These two have to be larger than the distance between the electromagnetic and hadronic
  /// calorimeters, which is up to 2 m.
  double coneApproachMaxSeparation{3000};
  double maxClusterDirProjection{3000};
  double minClusterDirProjection{-10};
  double tanConeAngleFine{0.3};
  double tanConeAngleCoarse{0.5};
  double additionalPadWidthsFine{2.5};
  double additionalPadWidthsCoarse{2.5};
  double maxTrackSeedSeparation{100};
  unsigned int maxLayersToTrackSeed{3};
  unsigned int maxLayersToTrackLikeHit{3};
  double trackPathWidth{2};
};

/// Association of tracks with clusters. The parallel distance has to cover the depth of the hits
/// in the endcaps, which are in the middle of the crystals or towers.
struct PandoraTrackClusterAssociationConfig {
  double maxTrackClusterDistance{100};
  unsigned int maxSearchLayer{9};
  double parallelDistanceCut{250};
  double minTrackClusterCosAngle{0};
  double lowEnergyCut{0.2};
};

/// Creation of the particle flow objects.
struct PandoraPfoCreationConfig {
  double minClusterHadronicEnergy{0.1};
  double minClusterElectromagneticEnergy{0.1};
  unsigned int minHitsInCluster{3};
};

/// Configuration for the PandoraPFA-based particle flow algorithm.
struct PandoraPFAConfig {

  /// Pandora algorithm settings XML file. A relative path is looked up in the working directory
  /// first, and then in the directory where EICrecon installs its Pandora settings.
  std::string pandoraSettingsFile{"PandoraPFASettings.xml"};

  /// Values for the settings, which replace those in the settings file.
  PandoraEmShowerIdConfig emShowerId{};
  PandoraElectronIdConfig electronId{};
  PandoraConeClusteringConfig coneClustering{};
  PandoraTrackClusterAssociationConfig trackClusterAssociation{};
  PandoraPfoCreationConfig pfoCreation{};
  /// Further changes to the settings, as "Section/Parameter=value", for parameters which are
  /// not listed above. The parameter must be present in the file. These are applied last.
  std::vector<std::string> settingsOverrides;

  /// Calorimeters, ordered from the inside to the outside within each region.
  std::vector<PandoraCalorimeterConfig> calorimeters;

  PandoraCaloHitConfig ecalBarrelImaging{};
  PandoraCaloHitConfig ecalBarrelScFi{};
  PandoraCaloHitConfig ecalEndcapN{};
  PandoraCaloHitConfig ecalEndcapP{};
  PandoraCaloHitConfig hcalBarrel{};
  PandoraCaloHitConfig hcalEndcapN{};
  PandoraCaloHitConfig hcalEndcapP{};
  PandoraCaloHitConfig hcalEndcapPInsert{};

}; // end PandoraPFAConfig

} // namespace eicrecon
