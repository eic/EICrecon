// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#pragma once

#include <Objects/CartesianVector.h>
#include <Pandora/StatusCodes.h>
#include <Plugins/BFieldPlugin.h>
#include <Xml/tinyxml.h>
#include <algorithm>
#include <cmath>

namespace eicrecon {

/// Uniform magnetic field, which LCContent uses to extrapolate tracks into the calorimeters.
///
/// The algorithms of LCContent only ask for the field at the interaction point.
class PandoraBFieldPlugin : public pandora::BFieldPlugin {
public:
  /// @param bz Magnetic field along z [T]. Only the magnitude is used, see PandoraCoordinates.
  explicit PandoraBFieldPlugin(double bz)
      : m_bField(std::max(static_cast<float>(std::abs(bz)), kMinField)) {}

  float GetBField(const pandora::CartesianVector& /* position */) const override {
    return m_bField;
  }

private:
  /// Pandora cannot make a helix without field; tracks are practically straight in this one
  static constexpr float kMinField = 1e-3F;

  pandora::StatusCode ReadSettings(const pandora::TiXmlHandle /* xmlHandle */) override {
    return pandora::STATUS_CODE_SUCCESS;
  }

  float m_bField;
};

} // namespace eicrecon
