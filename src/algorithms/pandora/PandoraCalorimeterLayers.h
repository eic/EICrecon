// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#pragma once

#include <DD4hep/Detector.h>
#include <edm4eic/TrackPoint.h>
#include <cstdint>
#include <vector>

#include "PandoraPFAConfig.h"

namespace eicrecon {

/// Position and layering of the calorimeters, with all distances in mm.
///
/// Pandora orders hits by pseudo-layer, a depth index which counts outwards from the interaction
/// point and continues from the electromagnetic into the hadronic calorimeters.
class PandoraCalorimeterLayers {
public:
  /// Pseudo-layer at the interaction point, and of the first layer of the first calorimeter.
  static constexpr unsigned int kFirstPseudoLayer = 1;

  struct Calorimeter {
    std::uint64_t system;
    PandoraCaloRegion region;
    double front;
    double acceptanceMin;
    double acceptanceMax;
    double layerThickness;
    unsigned int nLayers;
    unsigned int firstPseudoLayer;
  };

  /// Evaluate the expressions in @p config with the constants of @p detector.
  /// @throws std::runtime_error if a calorimeter is not usable.
  PandoraCalorimeterLayers(const std::vector<PandoraCalorimeterConfig>& config,
                           const dd4hep::Detector& detector);

  /// Pseudo-layer for a position [mm].
  unsigned int pseudoLayer(double x, double y, double z) const;

  /// The calorimeter whose front face is crossed at @p point, or nullptr if there is none.
  const Calorimeter* find(const edm4eic::TrackPoint& point) const;

private:
  std::vector<Calorimeter> m_calorimeters;
};

} // namespace eicrecon
