// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#include "PandoraCalorimeterLayers.h"

#include <DD4hep/Handle.h>
#include <Evaluator/DD4hepUnits.h>
#include <edm4hep/Vector3f.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>

#include "algorithms/pandora/PandoraPFAConfig.h"

namespace eicrecon {

namespace {

  /// Coordinate along which the layers are stacked; negative on the wrong side of an endcap.
  double depthCoordinate(PandoraCaloRegion region, double r, double z) {
    switch (region) {
    case PandoraCaloRegion::BACKWARD_ENDCAP:
      return -z;
    case PandoraCaloRegion::FORWARD_ENDCAP:
      return z;
    default:
      return r;
    }
  }

  /// Distance by which a position is outside of the acceptance; 0 when inside.
  double distanceToAcceptance(const PandoraCalorimeterLayers::Calorimeter& calorimeter, double r,
                              double z) {
    const double transverse = (calorimeter.region == PandoraCaloRegion::BARREL) ? z : r;
    return std::max(
        {0.0, calorimeter.acceptanceMin - transverse, transverse - calorimeter.acceptanceMax});
  }

} // namespace

PandoraCalorimeterLayers::PandoraCalorimeterLayers(
    const std::vector<PandoraCalorimeterConfig>& config, const dd4hep::Detector& detector) {
  if (config.empty()) {
    throw std::runtime_error("PandoraPFA: no calorimeters are configured");
  }

  const auto toMillimeter = [](const std::string& expression) {
    return dd4hep::_toDouble(expression) / dd4hep::mm;
  };

  std::map<PandoraCaloRegion, unsigned int> nextPseudoLayer;
  for (const auto& entry : config) {
    auto& firstPseudoLayer =
        nextPseudoLayer.try_emplace(entry.region, kFirstPseudoLayer).first->second;
    const Calorimeter calorimeter{
        .system           = static_cast<std::uint64_t>(detector.constant<long>(entry.id)),
        .region           = entry.region,
        .front            = toMillimeter(entry.front),
        .acceptanceMin    = toMillimeter(entry.acceptanceMin),
        .acceptanceMax    = toMillimeter(entry.acceptanceMax),
        .layerThickness   = toMillimeter(entry.layerThickness),
        .nLayers          = entry.nLayers,
        .firstPseudoLayer = firstPseudoLayer,
    };
    if (!(calorimeter.layerThickness > 0) || calorimeter.nLayers == 0) {
      throw std::runtime_error("PandoraPFA: calorimeter '" + entry.id + "' has no layers");
    }
    firstPseudoLayer += calorimeter.nLayers;
    m_calorimeters.push_back(calorimeter);
  }
}

unsigned int PandoraCalorimeterLayers::pseudoLayer(double x, double y, double z) const {
  const double r = std::hypot(x, y);

  // Of the calorimeters whose front face is before this position, take the one which covers it.
  // Within a region this can be several, of which the last one is the right one.
  const Calorimeter* best = nullptr;
  double bestDistance     = 0;
  for (const auto& calorimeter : m_calorimeters) {
    if (depthCoordinate(calorimeter.region, r, z) < calorimeter.front) {
      continue;
    }
    const double distance = distanceToAcceptance(calorimeter, r, z);
    if (best == nullptr || distance < bestDistance ||
        (distance == bestDistance && calorimeter.front > best->front)) {
      best         = &calorimeter;
      bestDistance = distance;
    }
  }
  if (best == nullptr) {
    return kFirstPseudoLayer;
  }

  const double layer =
      std::floor((depthCoordinate(best->region, r, z) - best->front) / best->layerThickness);
  return best->firstPseudoLayer +
         static_cast<unsigned int>(std::min(layer, static_cast<double>(best->nLayers - 1)));
}

const PandoraCalorimeterLayers::Calorimeter*
PandoraCalorimeterLayers::find(const edm4eic::TrackPoint& point) const {
  const double r = std::hypot(point.position.x, point.position.y);
  for (const auto& calorimeter : m_calorimeters) {
    // The projection surfaces can extend beyond the calorimeters
    if (calorimeter.system == point.system &&
        distanceToAcceptance(calorimeter, r, point.position.z) == 0) {
      return &calorimeter;
    }
  }
  return nullptr;
}

} // namespace eicrecon
