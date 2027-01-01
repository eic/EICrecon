// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#pragma once

#include <Objects/CartesianVector.h>
#include <Pandora/StatusCodes.h>
#include <Plugins/PseudoLayerPlugin.h>
#include <Xml/tinyxml.h>
#include <utility>

#include "PandoraCalorimeterLayers.h"

namespace eicrecon {

/// Assigns pseudo-layers to hits.
///
/// The plugin which comes with LCContent requires endcaps which are mirror images of each other,
/// and is therefore not usable for an asymmetric detector.
class PandoraPseudoLayerPlugin : public pandora::PseudoLayerPlugin {
public:
  explicit PandoraPseudoLayerPlugin(PandoraCalorimeterLayers layers)
      : m_layers(std::move(layers)) {}

  unsigned int GetPseudoLayer(const pandora::CartesianVector& position) const override {
    return m_layers.pseudoLayer(position.GetX(), position.GetY(), position.GetZ());
  }

  unsigned int GetPseudoLayerAtIp() const override {
    return PandoraCalorimeterLayers::kFirstPseudoLayer;
  }

private:
  pandora::StatusCode ReadSettings(const pandora::TiXmlHandle /* xmlHandle */) override {
    return pandora::STATUS_CODE_SUCCESS;
  }

  PandoraCalorimeterLayers m_layers;
};

} // namespace eicrecon
