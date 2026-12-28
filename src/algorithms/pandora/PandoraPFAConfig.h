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

/// Configuration for the PandoraPFA-based particle flow algorithm.
struct PandoraPFAConfig {

  /// Pandora algorithm settings XML file. A relative path is looked up in the working directory
  /// first, and then in the directory where EICrecon installs its Pandora settings.
  std::string pandoraSettingsFile{"PandoraPFASettings.xml"};

  /// Changes to the values in the settings file, as "Section/Parameter=value", for example
  /// "PfoCreation/MinClusterHadronicEnergy=0.5". The parameter must be present in the file.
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
